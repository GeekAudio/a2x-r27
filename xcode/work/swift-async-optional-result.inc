/* One complete value shape: AsyncStream<Optional<Array<T>>>.Iterator.next.
 * Native outer.none = 2; ARM outer.none = 1. Both payload cases (inner.none
 * = 0, or a real Array storage reference) already share their representation.
 * Deeper Optional payloads have additional provenance ambiguities and are
 * deliberately not claimed here. Exact standard-library descriptors and
 * current complete value-witness layouts prove the shape before conversion.
 * This function writes only its caller-owned output word, never a Swift value.
 */
static int a2x_array_optional_layout(uintptr_t metadata, uint32_t flags,
                                     uint32_t extra) {
    uintptr_t witness = 0;
    struct { uint64_t size, stride; uint32_t flags, extra; } layout;
    if (metadata < 8 || !sab_read(metadata-8, &witness, sizeof witness) ||
        !witness || witness > UINTPTR_MAX-64 ||
        !sab_read(witness+64, &layout, sizeof layout)) return 0;
    return layout.size == 8 && layout.stride == 8 &&
           layout.flags == flags && layout.extra == extra;
}
static int a2x_array_optional_result_view(uintptr_t base, uintptr_t iterator,
                                         uintptr_t native_word,
                                         uintptr_t *guest_word) {
    *guest_word = native_word;
    uintptr_t type[3];
    if (!sab_read(iterator, type, sizeof type) || type[0] != 0x200 ||
        !sab_descriptor(base, type[1], sab_iterator_desc, "$sScS8IteratorVMn")) return 0;
    uintptr_t optional = type[2];
    if (!sab_read(optional, type, sizeof type) || type[0] != 0x202 ||
        !sab_descriptor(base, type[1], sab_optional_desc, "$sSqMn") ||
        !a2x_array_optional_layout(optional, 0x210007u, 0x7ffffffeu)) return 0;
    uintptr_t array = type[2];
    if (!sab_read(array, type, sizeof type) || type[0] != 0x200 ||
        !sab_descriptor(base, type[1], sab_array_desc, "$sSaMn") ||
        !a2x_array_optional_layout(array, 0x10007u, 0x7fffffffu)) return 0;
    if (native_word == 2) *guest_word = 1;
    return 1;
}
