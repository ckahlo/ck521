Headers for the freestanding cross build (`make m4`): a minimal `stdint.h`,
an empty `string.h`, and `stub.h` declaring `memcpy` and `memset`. They stand
in for a target libc only to compile; on the device, link against your own.
