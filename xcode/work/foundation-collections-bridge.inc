/* Public Foundation C callback records are by-value aggregates. ARM64
 * supplies pointers to caller copies; x86_64 SysV places their bytes on the
 * stack. Native Foundation copies the records; preserve its ownership rules.
 */
#if A2X_FOUNDATION_COLLECTIONS
struct a2x_map_keys {word hash,equal,retain,release,describe,not_a_key;};
struct a2x_map_values {word retain,release,describe;};
struct a2x_hash_callbacks {word hash,equal,retain,release,describe;};
_Static_assert(sizeof(struct a2x_map_keys)==48,"NSMapTableKeyCallBacks layout");
_Static_assert(sizeof(struct a2x_map_values)==24,"NSMapTableValueCallBacks layout");
_Static_assert(sizeof(struct a2x_hash_callbacks)==40,"NSHashTableCallBacks layout");
static int a2x_foundation_collection_api(const char *name) {
    if(!name)return 0;if(*name=='_')name++;
    return !strcmp(name,"NSCreateMapTable")?1:!strcmp(name,"NSCreateMapTableWithZone")?2:
           !strcmp(name,"NSCreateHashTable")?3:!strcmp(name,"NSCreateHashTableWithZone")?4:0;
}
static int a2x_foundation_collection_call(word base,const char *name,word target,word *xs) {
    int api=a2x_foundation_collection_api(name);if(!api)return 0;
    word (*callback)(word)=(void*)(base+0x3390); /* exact r27 __arm2x86_cbarg */
    if(api<=2) {
        struct a2x_map_keys keys;struct a2x_map_values values;
        memcpy(&keys,(void*)xs[0],sizeof keys);memcpy(&values,(void*)xs[1],sizeof values);
        keys.hash=callback(keys.hash);keys.equal=callback(keys.equal);
        keys.retain=callback(keys.retain);keys.release=callback(keys.release);keys.describe=callback(keys.describe);
        values.retain=callback(values.retain);values.release=callback(values.release);values.describe=callback(values.describe);
        /* not_a_key is data, never a callback. Native callback addresses and
         * NULL remain unchanged; caller-owned records are not modified. */
        xs[0]=api==1?((word(*)(struct a2x_map_keys,struct a2x_map_values,word))target)(keys,values,xs[2]):
                      ((word(*)(struct a2x_map_keys,struct a2x_map_values,word,void*))target)(keys,values,xs[2],(void*)xs[3]);
    } else {
        struct a2x_hash_callbacks keys;memcpy(&keys,(void*)xs[0],sizeof keys);
        keys.hash=callback(keys.hash);keys.equal=callback(keys.equal);keys.retain=callback(keys.retain);
        keys.release=callback(keys.release);keys.describe=callback(keys.describe);
        xs[0]=api==3?((word(*)(struct a2x_hash_callbacks,word))target)(keys,xs[1]):
                      ((word(*)(struct a2x_hash_callbacks,word,void*))target)(keys,xs[1],(void*)xs[2]);
    }
    return 1;
}
#endif
