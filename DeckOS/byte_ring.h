// =====================================================================
//  ByteRing: the buffer between the network task (writes stream bytes) and
//  the decode task (reads them). One writer + one reader, no locks: each side
//  only moves its own index, published with acquire/release atomics.
//  Storage comes from the heap in begin() and goes back in end().
//  Plain C++ so ralph/tests can build it on the PC.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>

class ByteRing {
public:
  ~ByteRing() { end(); }

  bool begin(size_t capacity) {
    end();
    // one spare slot tells "full" from "empty"
    storage = (uint8_t*)malloc(capacity + 1);
    if (!storage) return false;
    storageSize = capacity + 1;
    readIndex.store(0); writeIndex.store(0);
    return true;
  }

  void end() { free(storage); storage = nullptr; storageSize = 0; readIndex.store(0); writeIndex.store(0); }

  size_t capacity() const { return storageSize ? storageSize - 1 : 0; }

  size_t available() const {
    size_t write = writeIndex.load(std::memory_order_acquire), read = readIndex.load(std::memory_order_acquire);
    return write >= read ? write - read : storageSize - read + write;
  }

  size_t freeSpace() const { return capacity() - available(); }

  size_t write(const uint8_t* data, size_t length) {
    if (!storage) return 0;
    size_t read = readIndex.load(std::memory_order_acquire), write = writeIndex.load(std::memory_order_relaxed);
    size_t used = write >= read ? write - read : storageSize - read + write;
    size_t room = storageSize - 1 - used;
    if (length > room) length = room;
    size_t firstPart = storageSize - write < length ? storageSize - write : length;
    memcpy(storage + write, data, firstPart);
    memcpy(storage, data + firstPart, length - firstPart);
    writeIndex.store((write + length) % storageSize, std::memory_order_release);
    return length;
  }

  size_t peek(uint8_t* out, size_t length) const {
    if (!storage) return 0;
    size_t write = writeIndex.load(std::memory_order_acquire), read = readIndex.load(std::memory_order_relaxed);
    size_t ready = write >= read ? write - read : storageSize - read + write;
    if (length > ready) length = ready;
    size_t firstPart = storageSize - read < length ? storageSize - read : length;
    memcpy(out, storage + read, firstPart);
    memcpy(out + firstPart, storage, length - firstPart);
    return length;
  }

  void discard(size_t length) {
    if (!storage) return;
    size_t ready = available();
    if (length > ready) length = ready;
    readIndex.store((readIndex.load(std::memory_order_relaxed) + length) % storageSize, std::memory_order_release);
  }

  size_t read(uint8_t* out, size_t length) {
    size_t got = peek(out, length);
    discard(got);
    return got;
  }

  void clear() { readIndex.store(0); writeIndex.store(0); }

  // While FIFO operations are suspended. Callers synchronize scratch access and clear before resuming the FIFO.
  uint8_t* scratchWhileParked() { return storage; }

private:
  uint8_t* storage = nullptr;
  size_t storageSize = 0;
  std::atomic<size_t> readIndex{0}, writeIndex{0};
};
