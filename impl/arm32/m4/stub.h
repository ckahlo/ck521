/* minimal freestanding stubs so the sources compile without a target libc */
typedef unsigned long size_t;
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
