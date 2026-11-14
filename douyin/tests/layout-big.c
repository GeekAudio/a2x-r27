static volatile unsigned char storage[0x3f000000];
int layout_big(void) {
    if (storage[0] || storage[sizeof(storage) - 1]) return -1;
    storage[0] = 7;
    storage[sizeof(storage) - 1] = 11;
    return storage[0] + storage[sizeof(storage) - 1];
}
