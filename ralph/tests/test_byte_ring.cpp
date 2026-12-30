// REQUIRES: byte_ring.h
// The buffer between the network task (writes stream bytes) and the decode task (reads them).
//
// DeckOS/byte_ring.h (plain C++, <atomic> allowed):
//   class ByteRing {                     // one writer task + one reader task, no locks
//   public:
//     bool begin(size_t capacity);       // allocates `capacity` usable bytes on the heap; false if no memory
//     void end();                        // frees it
//     size_t capacity() const;
//     size_t available() const;          // bytes ready to read
//     size_t freeSpace() const;          // bytes that can be written
//     size_t write(const uint8_t* data, size_t length);   // writer only: copies as much as fits, returns how much
//     size_t read(uint8_t* out, size_t length);           // reader only: copies + removes up to length, returns how much
//     size_t peek(uint8_t* out, size_t length) const;     // reader only: copies without removing
//     void discard(size_t length);                         // reader only: removes up to length
//     void clear();                                        // only while neither side is running
//   };
#include "test_support.h"
#include "byte_ring.h"
#include <thread>
#include <vector>

int main() {
  ByteRing ring;
  CHECK(ring.begin(100), "begin");
  CHECK_EQUAL_INT(ring.capacity(), 100, "capacity");
  CHECK_EQUAL_INT(ring.available(), 0, "empty");
  CHECK_EQUAL_INT(ring.freeSpace(), 100, "all free");

  uint8_t data[256], out[256];
  for (int index = 0; index < 256; ++index) data[index] = (uint8_t)index;
  CHECK_EQUAL_INT(ring.write(data, 60), 60, "write 60");
  CHECK_EQUAL_INT(ring.write(data + 60, 60), 40, "only 40 more fit");
  CHECK_EQUAL_INT(ring.available(), 100, "full");
  CHECK_EQUAL_INT(ring.freeSpace(), 0, "no room");
  CHECK_EQUAL_INT(ring.peek(out, 10), 10, "peek");
  CHECK(out[0] == 0 && out[9] == 9, "peek content");
  CHECK_EQUAL_INT(ring.available(), 100, "peek doesn't remove");
  CHECK_EQUAL_INT(ring.read(out, 70), 70, "read 70");
  CHECK(out[0] == 0 && out[69] == 69, "read content");
  // wrap-around: 30 left (70..99), write 50 more (100..149) across the end of the storage
  CHECK_EQUAL_INT(ring.write(data + 100, 50), 50, "write across the wrap");
  CHECK_EQUAL_INT(ring.read(out, 200), 80, "read everything left");
  bool inOrder = true;
  for (int index = 0; index < 80; ++index) if (out[index] != (uint8_t)(70 + index)) inOrder = false;
  CHECK(inOrder, "bytes come out in order across the wrap");
  ring.write(data, 20);
  ring.discard(15);
  CHECK_EQUAL_INT(ring.available(), 5, "discard");
  ring.read(out, 5);
  CHECK(out[0] == 15, "discard removed the oldest bytes");
  ring.clear();
  CHECK_EQUAL_INT(ring.available(), 0, "clear");
  ring.end();

  // one writer thread and one reader thread, 2 MB through a 4 KB ring: nothing lost, nothing out of order
  ByteRing shared;
  CHECK(shared.begin(4096), "begin 4 KB");
  const size_t totalBytes = 2 * 1024 * 1024;
  bool threadOrderOk = true;
  std::thread writer([&] {
    size_t sent = 0; uint8_t block[333];
    while (sent < totalBytes) {
      size_t length = sizeof(block) < totalBytes - sent ? sizeof(block) : totalBytes - sent;
      for (size_t index = 0; index < length; ++index) block[index] = (uint8_t)((sent + index) * 31);
      size_t written = 0;
      while (written < length) written += shared.write(block + written, length - written);
      sent += length;
    }
  });
  size_t received = 0; uint8_t block[517];
  while (received < totalBytes) {
    size_t got = shared.read(block, sizeof(block));
    for (size_t index = 0; index < got; ++index) if (block[index] != (uint8_t)((received + index) * 31)) threadOrderOk = false;
    received += got;
  }
  writer.join();
  CHECK(threadOrderOk, "2 MB through two threads arrives intact and in order");
  CHECK_EQUAL_INT(received, totalBytes, "all bytes received");
  shared.end();
  return finishTests("Byte ring");
}
