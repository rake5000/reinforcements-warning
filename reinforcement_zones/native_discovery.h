/* Native layouts audited against Trigger_Server::Trigger and Waypoints::SerializeRead. */
enum { SERVER_ENTITY_LIMIT=12000, MAX_ENTITY_TARGETS=4096, SPAWN_SLOTS=6 };

static uintptr_t discovery_type(uintptr_t object){
    uintptr_t vtable=0, type=0;
    if(read_memory(object,&vtable,sizeof vtable) && vtable)
        read_memory(vtable+8,&type,sizeof type);
    return type;
}

// Template vtables start with GetType; entity vtables place it in slot one.
static bool discovery_human_template(uintptr_t object){
    uintptr_t vtable=0, type=0;
    return read_memory(object,&vtable,sizeof vtable) &&
           read_memory(vtable,&type,sizeof type) && type==human_template_type;
}

static bool discovery_targets(uintptr_t entity, uintptr_t *ids, int32_t *count){
    return read_memory(entity+0x58,ids,sizeof *ids) &&
           read_memory(entity+0x60,count,sizeof *count) &&
           *count>=0 && *count<=MAX_ENTITY_TARGETS && (*count==0 || *ids);
}

static unsigned discovery_hostile_count(uintptr_t trigger){
    uintptr_t templates[SPAWN_SLOTS];
    int32_t quantities[SPAWN_SLOTS];
    if(!read_memory(trigger+0x120,templates,sizeof templates) ||
       !read_memory(trigger+0x150,quantities,sizeof quantities))return false;
    uint64_t count=0;
    for(unsigned i=0;i<SPAWN_SLOTS && templates[i];++i){
        uint32_t type=0;
        if(quantities[i]>0 && discovery_human_template(templates[i]) &&
           read_memory(templates[i]+0x100,&type,sizeof type) && type==1)count+=(unsigned)quantities[i];
    }
    return count>UINT32_MAX?UINT32_MAX:(unsigned)count;
}

/* Dedicated Spawner layout and ObjectLibrary hash lookup audited on 114-B and statically matched on 115.
 * Read only: no game function calls or clone XML traversal. */
static uintptr_t discovery_template_by_hash(uint32_t hash){
    uintptr_t library=0,sentinel=0,buckets=0,bounds[2];
    uint64_t mask=0,index=UINT64_C(14695981039346656037);
    if(!object_library_slot||!read_memory(object_library_slot,&library,sizeof library)||!library||
       !read_memory(library+0x08,&sentinel,sizeof sentinel)||!sentinel||
       !read_memory(library+0x18,&buckets,sizeof buckets)||!buckets||
       !read_memory(library+0x30,&mask,sizeof mask)||mask>0xffffff)return 0;
    for(unsigned i=0;i<4;++i){
        index^=(hash>>(8*i))&0xff;
        index*=UINT64_C(1099511628211);
    }
    if(!read_memory(buckets+0x10*(index&mask),bounds,sizeof bounds)||
       !bounds[0]||!bounds[1])return 0;
    uintptr_t node=bounds[1];
    for(unsigned i=0;i<SERVER_ENTITY_LIMIT&&node&&node!=sentinel;++i){
        uint32_t key=0;
        uintptr_t value=0,previous=0;
        if(!read_memory(node+0x10,&key,sizeof key))return 0;
        if(key==hash){
            return read_memory(node+0x18,&value,sizeof value)?value:0;
        }
        if(node==bounds[0]||!read_memory(node+0x08,&previous,sizeof previous)||previous==node)break;
        node=previous;
    }
    return 0;
}

static bool discovery_hostile_spawner(uintptr_t entity){
    uint32_t hash=0,type=0;
    if(!spawner_type||discovery_type(entity)!=spawner_type||
       !read_memory(entity+0x138,&hash,sizeof hash))return false;
    uintptr_t human=discovery_template_by_hash(hash);
    return human&&discovery_human_template(human)&&
           read_memory(human+0x100,&type,sizeof type)&&type==1;
}

static bool discovery_spawner_entry(uintptr_t entity,Entry *entry){
    if(!read_memory(entity+0x6c,entry->position,sizeof entry->position))return false;
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(entry->position[axis]))return false;
    if(fabsf(entry->position[1]-0.1f)<0.00001f)entry->position[1]=0;
    entry->radius=0;
    return true;
}

static bool discovery_entry(uintptr_t route,Entry *entry){
    uintptr_t points=0, details=0;
    int32_t count=0, detail_count=0;
    if(!read_memory(route+0x170,&count,sizeof count) || count<=0 ||
       !read_memory(route+0x168,&points,sizeof points) ||
       !read_memory(points,entry->position,sizeof entry->position) ||
       !read_memory(route+0x188,&detail_count,sizeof detail_count) || detail_count<=0 ||
       !read_memory(route+0x180,&details,sizeof details) ||
       !read_memory(details ? details+8 : 0,&entry->radius,sizeof entry->radius))return false;
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(entry->position[axis]))return false;
    if(!isfinite(entry->radius)||entry->radius<0)return false;
    if(fabsf(entry->position[1]-0.1f)<0.00001f)entry->position[1]=0;
    // The game defaults omitted radii to 1.2 m. Preserve the old point icon for that default.
    if(entry->radius==1.2f)entry->radius=0;
    return true;
}

static bool discovery_add(Entry entry, Source source, unsigned *source_count){
    unsigned group=0;
    for(;group<entry_count;++group){
        const Entry *existing=&entries[group];
        float x=existing->position[0]-entry.position[0];
        float y=existing->position[1]-entry.position[1];
        float z=existing->position[2]-entry.position[2];
        if(existing->radius==entry.radius &&
           ((!x&&!y&&!z)||(!entry.radius && x*x+y*y+z*z<2.25f)))break;
    }
    if(group<entry_count){
        const Entry *existing=&entries[group];
        for(unsigned j=0;j<existing->count;++j)
            if(sources[existing->first+j].id==source.id)return true;
    }
    if(*source_count>=MAX_SOURCES || (group==entry_count && entry_count>=MAX_MARKERS))return false;
    if(group==entry_count){
        entry.first=*source_count;
        entries[entry_count++]=entry;
    }
    Entry *existing=&entries[group];
    unsigned slot=existing->first+existing->count;
    memmove(sources+slot+1,sources+slot,(*source_count-slot)*sizeof sources[0]);
    sources[slot]=source;
    ++existing->count;
    ++*source_count;
    for(unsigned j=group+1;j<entry_count;++j)++entries[j].first;
    return true;
}

static bool discover_reinforcements(uintptr_t server,unsigned *unresolved){
    uintptr_t map=0, entities[SERVER_ENTITY_LIMIT];
    bool referenced[SERVER_ENTITY_LIMIT]={0};
    if(!read_memory(server+0x28,&map,sizeof map)||!map||
       !entity_capacity||entity_capacity>SERVER_ENTITY_LIMIT||
       !read_memory(server+0x2e8,entities,entity_capacity*sizeof entities[0]))return false;
    // Reverse links matter even when the referencing entity is not a spawn trigger.
    for(unsigned id=1;id<entity_capacity;++id){
        uintptr_t list;
        int32_t count;
        if(!entities[id]||!discovery_targets(entities[id],&list,&count))continue;
        for(int32_t j=0;j<count;++j){
            uint32_t target;
            if(!read_memory(list+4*(uintptr_t)j,&target,sizeof target))break;
            if(target<entity_capacity)referenced[target]=true;
        }
    }
    entry_count=0;
    unsigned source_count=0;
    for(unsigned id=1;id<entity_capacity;++id){
        uintptr_t trigger=entities[id];
        if(discovery_type(trigger)!=trigger_type)continue;
        unsigned inline_count=discovery_hostile_count(trigger),spawner_count=0;
        uintptr_t list=0;
        int32_t count=0;
        bool valid_targets=discovery_targets(trigger,&list,&count);
        bool spawners[MAX_ENTITY_TARGETS]={0};
        if(spawner_type&&valid_targets){
            for(int32_t j=0;j<count;++j){
                uint32_t target;
                if(!read_memory(list+4*(uintptr_t)j,&target,sizeof target))break;
                if(target<entity_capacity&&discovery_hostile_spawner(entities[target])){
                    spawners[j]=true;
                    ++spawner_count;
                }
            }
        }
        if(!inline_count&&!spawner_count)continue;
        float origin[3];
        bool found=false;
        if(valid_targets&&read_memory(trigger+0x6c,origin,sizeof origin)&&
           isfinite(origin[0])&&isfinite(origin[2])){
            for(int32_t j=0;j<count;++j){
                uint32_t target;
                if(!read_memory(list+4*(uintptr_t)j,&target,sizeof target))break;
                if(target>=entity_capacity)continue;
                Entry entry={0};
                Source source={id,origin[0],origin[2],referenced[id],spawner_count};
                bool valid=spawners[j]?discovery_spawner_entry(entities[target],&entry):
                    inline_count&&discovery_type(entities[target])==waypoints_type&&
                    discovery_entry(entities[target],&entry);
                if(valid&&discovery_add(entry,source,&source_count))found=true;
            }
        }
        if(!found)++*unresolved;
    }
    return true;
}
