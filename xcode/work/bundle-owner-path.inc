/* Return the owning bundle prefix of an actual guest image path. A nested
 * framework or Contents/MacOS executable owns its own resources. No path or
 * bundle is invented, and the caller's existing buffer limit is preserved. */
#include <stddef.h>
#include <string.h>
static size_t a2x_bundle_owner_length(const char *path,size_t capacity) {
    if(!path || !capacity)return 0;
    const char *owner=NULL,*at=path;
    while((at=strstr(at,".framework/"))) {owner=at+10;at++;}
    at=path;
    while((at=strstr(at,"/Contents/MacOS/"))) {
        if(!owner || at>owner)owner=at;
        at++;
    }
    size_t length=owner?(size_t)(owner-path):0;
    return length && length<capacity?length:0;
}
