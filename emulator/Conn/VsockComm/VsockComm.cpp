// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include "VsockComm.h"
#include <log/log.h>
#include <unistd.h>
#include <android/hardware/automotive/vehicle/VehiclePropValue.pb.h>
#include <VehicleHalProto.pb.h>
#include <errno.h>
#include <sys/socket.h>
#include <arpa/inet.h>

#define LOG_TAG "VsockComm"

namespace android {
namespace hardware {
namespace automotive {
namespace vehicle {
namespace V2_0 {
namespace impl {

// Default port for ConnectorRegistry in emu-main-next's avd_info.cc
static constexpr int DEFAULT_HOST_VSOCK_PORT = 5000;

static bool readAll(int fd, void* buf, size_t count) {
    size_t totalRead = 0;
    uint8_t* ptr = static_cast<uint8_t*>(buf);
    while (totalRead < count) {
        int n = ::read(fd, ptr + totalRead, count - totalRead);
        if (n <= 0) return false;
        totalRead += n;
    }
    return true;
}

static bool writeAll(int fd, const void* buf, size_t count) {
    size_t totalWritten = 0;
    const uint8_t* ptr = static_cast<const uint8_t*>(buf);
    while (totalWritten < count) {
        int n = ::write(fd, ptr + totalWritten, count - totalWritten);
        if (n < 0) return false;
        totalWritten += n;
    }
    return true;
}

// Copies metadata and numeric arrays shared between host and guest structures.
// Using a template allows us to deduplicate logic for two different protobuf
// generated C++ classes (from different namespaces/definitions) that share
// identical field names and getter/setter signatures.
template <typename FromVal, typename ToVal>
void copyCommonFields(const FromVal& from, ToVal* to) {
    to->set_prop(from.prop());
    to->set_area_id(from.area_id());
    to->set_timestamp(from.timestamp());
    for (int i = 0; i < from.int32_values_size(); ++i) {
        to->add_int32_values(from.int32_values(i));
    }
    for (int i = 0; i < from.float_values_size(); ++i) {
        to->add_float_values(from.float_values(i));
    }
    for (int i = 0; i < from.int64_values_size(); ++i) {
        to->add_int64_values(from.int64_values(i));
    }
}

void convertToHostAidl(
        const vhal_proto::VehiclePropValue& guest_prop_val,
        android::hardware::automotive::vehicle::proto::VehiclePropValue*
                host_prop_val) {
    copyCommonFields(guest_prop_val, host_prop_val);
    if (guest_prop_val.has_bytes_value()) {
        host_prop_val->set_byte_values(guest_prop_val.bytes_value());
    }
    if (guest_prop_val.has_string_value()) {
        host_prop_val->set_string_value(guest_prop_val.string_value());
    }
}

void convertToEmulatorMessage(
        const android::hardware::automotive::vehicle::proto::VehiclePropValue&
                host_prop_val,
        vhal_proto::VehiclePropValue* guest_prop_val) {
    copyCommonFields(host_prop_val, guest_prop_val);
    if (host_prop_val.byte_values().size() > 0) {
        guest_prop_val->set_bytes_value(host_prop_val.byte_values());
    }
    if (host_prop_val.string_value().size() > 0) {
        guest_prop_val->set_string_value(host_prop_val.string_value());
    }
}

VsockComm::VsockComm(MessageProcessor* messageProcessor)
    : CommConn(messageProcessor), mSocketFd(-1) {}

VsockComm::~VsockComm() {
    stop();
}

void VsockComm::start() {
    if (!connect()) {
        return;
    }

    // Send the routing string first as expected by Connector in emu-main-next
    std::string routing_str = "pipe:vehicle";
    std::vector<uint8_t> routing_data(routing_str.begin(), routing_str.end());
    routing_data.push_back(0); // Null terminator

    int ret = ::write(mSocketFd, routing_data.data(), routing_data.size());
    if (ret < 0) {
        ALOGE("Failed to send routing string: %s", strerror(errno));
        close(mSocketFd);
        mSocketFd = -1;
        return;
    }

    ALOGI("Vsock connected and routing string sent");

    CommConn::start(); // Starts the read thread in base class
}

void VsockComm::stop() {
    if (mSocketFd >= 0) {
        ::close(mSocketFd);
        mSocketFd = -1;
    }
    CommConn::stop();
}

bool VsockComm::connect() {
    mSocketFd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (mSocketFd < 0) {
        ALOGE("Failed to create vsock socket: %s", strerror(errno));
        return false;
    }

    struct sockaddr_vm addr;
    memset(&addr, 0, sizeof(addr));
    addr.svm_family = AF_VSOCK;
    addr.svm_port = DEFAULT_HOST_VSOCK_PORT;
    addr.svm_cid = 2; // VMADDR_CID_HOST

    if (::connect(mSocketFd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
        ALOGE("Failed to connect to vsock host: %s", strerror(errno));
        close(mSocketFd);
        mSocketFd = -1;
        return false;
    }

    return true;
}

std::vector<uint8_t> VsockComm::read() {
    // Read size first (4 bytes, big-endian)
    uint32_t network_size = 0;
    if (!readAll(mSocketFd, &network_size, sizeof(uint32_t))) {
        ALOGD("Connection closed on read size");
        return {};
    }

    uint32_t msgSize = ntohl(network_size);
    ALOGI("VsockComm::read msgSize: %u", msgSize);

    // Read payload
    std::vector<uint8_t> buffer(msgSize);
    if (!readAll(mSocketFd, buffer.data(), msgSize)) {
        ALOGD("Connection closed on read payload");
        return {};
    }
    ALOGI("VsockComm::read read %d bytes", msgSize);

    // Adapt new VehiclePropValue to EmulatorMessage.
    // The host emulator sends host_prop_val directly, but the rest of the
    // guest VHAL implementation still expects the EmulatorMessage wrapper.
    // This section acts as an adapter to maintain compatibility.
    android::hardware::automotive::vehicle::proto::VehiclePropValue host_prop_val;
    if (!host_prop_val.ParseFromArray(buffer.data(), buffer.size())) {
        ALOGE("Failed to parse received bytes as new VehiclePropValue");
        return {};
    }

    vhal_proto::EmulatorMessage emulator_msg;
    emulator_msg.set_msg_type(vhal_proto::SET_PROPERTY_CMD);

    vhal_proto::VehiclePropValue* guest_prop_val = emulator_msg.add_value();
    convertToEmulatorMessage(host_prop_val, guest_prop_val);

    int numBytes = emulator_msg.ByteSize();
    std::vector<uint8_t> serialized_buffer(static_cast<size_t>(numBytes));
    if (!emulator_msg.SerializeToArray(serialized_buffer.data(), numBytes)) {
        ALOGE("Failed to serialize EmulatorMessage");
        return {};
    }

    return serialized_buffer;
}

int VsockComm::write(const std::vector<uint8_t>& data) {
    vhal_proto::EmulatorMessage emulator_msg;
    std::vector<uint8_t> buffer_to_send = data; // Default to raw data

    if (emulator_msg.ParseFromArray(data.data(), data.size())) {
        if (emulator_msg.msg_type() == vhal_proto::SET_PROPERTY_ASYNC &&
            emulator_msg.value_size() > 0) {
            const vhal_proto::VehiclePropValue& guest_prop_val = emulator_msg.value(0);

            android::hardware::automotive::vehicle::proto::VehiclePropValue host_prop_val;
            convertToHostAidl(guest_prop_val, &host_prop_val);

            int numBytes = host_prop_val.ByteSize();
            buffer_to_send.resize(static_cast<size_t>(numBytes));
            if (host_prop_val.SerializeToArray(buffer_to_send.data(), numBytes)) {
                ALOGI("VsockComm::write: converted EmulatorMessage to host VehiclePropValue");
            } else {
                ALOGE("Failed to serialize host VehiclePropValue in write");
                buffer_to_send = data; // Fallback to raw data
            }
        }
    }

    // Send size first in network byte order
    uint32_t size = buffer_to_send.size();
    uint32_t network_size = htonl(size);

    if (!writeAll(mSocketFd, &network_size, sizeof(uint32_t))) {
        ALOGE("VsockComm::write failed to write size: %s", strerror(errno));
        return -1;
    }

    if (!writeAll(mSocketFd, buffer_to_send.data(), size)) {
        ALOGE("VsockComm::write failed to write payload: %s", strerror(errno));
        return -1;
    }

    ALOGI("VsockComm::write successfully sent %d bytes", size);
    return size + sizeof(uint32_t);
}

}  // impl
}  // namespace V2_0
}  // namespace vehicle
}  // namespace automotive
}  // namespace hardware
}  // namespace android
