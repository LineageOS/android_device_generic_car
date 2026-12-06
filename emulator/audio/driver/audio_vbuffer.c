/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#define LOG_TAG "audio_hw_generic_caremu"
// #define LOG_NDEBUG 0

#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include <log/log.h>

#include "audio_vbuffer.h"

#define MIN(a, b) (((a) < (b)) ? (a) : (b))

int audio_vbuffer_init(audio_vbuffer_t *audio_vbuffer, size_t frame_count,
                       size_t frame_size) {
  if (!audio_vbuffer) {
    return -EINVAL;
  }
  audio_vbuffer->frame_size = frame_size;
  // Usable capacity is frame_count - 1 due to single empty slot boundary.
  // We increment frame_count by 1 to maintain the requested usable capacity.
  audio_vbuffer->frame_count = frame_count + 1;
  size_t bytes = audio_vbuffer->frame_count * frame_size;
  audio_vbuffer->data = calloc(bytes, 1);
  if (!audio_vbuffer->data) {
    return -ENOMEM;
  }
  atomic_init(&audio_vbuffer->head, 0);
  atomic_init(&audio_vbuffer->tail, 0);
  return 0;
}

int audio_vbuffer_destroy(audio_vbuffer_t *audio_vbuffer) {
  if (!audio_vbuffer) {
    return -EINVAL;
  }
  free(audio_vbuffer->data);
  return 0;
}

int audio_vbuffer_live(audio_vbuffer_t *audio_vbuffer) {
  if (!audio_vbuffer) {
    return -EINVAL;
  }
  size_t head = atomic_load_explicit(&audio_vbuffer->head, memory_order_acquire);
  size_t tail = atomic_load_explicit(&audio_vbuffer->tail, memory_order_acquire);
  return (head - tail + audio_vbuffer->frame_count) % audio_vbuffer->frame_count;
}

int audio_vbuffer_dead(audio_vbuffer_t *audio_vbuffer) {
  if (!audio_vbuffer) {
    return -EINVAL;
  }
  return audio_vbuffer->frame_count - 1 - audio_vbuffer_live(audio_vbuffer);
}

size_t audio_vbuffer_write(audio_vbuffer_t *audio_vbuffer, const void *buffer,
                           size_t frame_count) {
  size_t tail = atomic_load_explicit(&audio_vbuffer->tail, memory_order_acquire);
  size_t head = atomic_load_explicit(&audio_vbuffer->head, memory_order_relaxed);

  size_t live = (head - tail + audio_vbuffer->frame_count) % audio_vbuffer->frame_count;
  size_t free_space = audio_vbuffer->frame_count - 1 - live;

  size_t to_write = MIN(frame_count, free_space);
  if (to_write == 0) {
    return 0;
  }

  size_t first_chunk = MIN(to_write, audio_vbuffer->frame_count - head);
  memcpy(&audio_vbuffer->data[head * audio_vbuffer->frame_size],
         buffer,
         first_chunk * audio_vbuffer->frame_size);

  if (first_chunk < to_write) {
    size_t second_chunk = to_write - first_chunk;
    memcpy(audio_vbuffer->data,
           (const uint8_t *)buffer + first_chunk * audio_vbuffer->frame_size,
           second_chunk * audio_vbuffer->frame_size);
  }

  atomic_store_explicit(&audio_vbuffer->head, (head + to_write) % audio_vbuffer->frame_count, memory_order_release);

  return to_write;
}

size_t audio_vbuffer_read(audio_vbuffer_t *audio_vbuffer, void *buffer,
                          size_t frame_count) {
  size_t head = atomic_load_explicit(&audio_vbuffer->head, memory_order_acquire);
  size_t tail = atomic_load_explicit(&audio_vbuffer->tail, memory_order_relaxed);

  size_t live = (head - tail + audio_vbuffer->frame_count) % audio_vbuffer->frame_count;

  size_t to_read = MIN(frame_count, live);
  if (to_read == 0) {
    return 0;
  }

  size_t first_chunk = MIN(to_read, audio_vbuffer->frame_count - tail);
  memcpy(buffer,
         &audio_vbuffer->data[tail * audio_vbuffer->frame_size],
         first_chunk * audio_vbuffer->frame_size);

  if (first_chunk < to_read) {
    size_t second_chunk = to_read - first_chunk;
    memcpy((uint8_t *)buffer + first_chunk * audio_vbuffer->frame_size,
           audio_vbuffer->data,
           second_chunk * audio_vbuffer->frame_size);
  }

  atomic_store_explicit(&audio_vbuffer->tail, (tail + to_read) % audio_vbuffer->frame_count, memory_order_release);

  return to_read;
}
