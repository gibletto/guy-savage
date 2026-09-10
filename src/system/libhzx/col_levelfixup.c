#include "mgs_type.h"
#include "libhzx.h"
#include "nav_data.h"
#include "../libfs/loader_types.h"
#include "../libgv/libgv.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

enum {
    NAV_HEADER=1, NAV_BAND, NAV_REGION, NAV_TREE, NAV_EDGE, NAV_PLANE,
    NAV_PAIR, NAV_IDS, NAV_INDEX, NAV_POINTER, NAV_DISTANCE,
    NAV_INTERIOR=127, NAV_FIXUP=128
};

typedef struct {
    const unsigned char *data;
    size_t size;
    unsigned char *objects, *references;
    uint32_t *map, *stack;
    size_t stack_capacity;
} NAV_READER;

struct _COL_LEVEL_RESOURCE {
    u_int references;
    const void *source;
    size_t source_size;
    COL_LEVEL_HDR *level;
};

static COL_LEVEL_RESOURCE *CurrentLevel;

static uint32_t NavWord(const NAV_READER *r,size_t offset)
{
    uint32_t word;
    memcpy(&word,r->data+offset,sizeof(word));
    return word;
}

static int NavClaim(NAV_READER *r,uint32_t offset,size_t size,int kind)
{
    size_t i,first=offset/4,words=(size+3)/4;
    if ((offset&3) || offset>r->size || size>r->size-offset) return 0;
    for (i=0;i<words;++i) if (r->objects[first+i]) return 0;
    r->objects[first]=(unsigned char)kind;
    for (i=1;i<words;++i) r->objects[first+i]=NAV_INTERIOR;
    return 1;
}

static int NavRef(NAV_READER *r,size_t slot,size_t count,size_t stride,int kind)
{
    uint32_t offset=NavWord(r,slot);
    if (r->references[slot/4]) return 0;
    if (!offset) {
        if (count) return 0;
    } else if (offset>r->size || count>(r->size-offset)/stride || (kind && (offset&3))) return 0;
    r->references[slot/4]=(unsigned char)(NAV_FIXUP|(count?kind:0));
    return 1;
}

#define NAV_REF(r,offset,type,field,count,stride,kind) \
    NavRef(r,(offset)+offsetof(type,field),count,stride,kind)
#define NAV_OPTIONAL(r,offset,type,field,stride,kind) \
    NAV_REF(r,offset,type,field,NavWord(r,(offset)+offsetof(type,field))!=0,stride,kind)

static int NavEdges(NAV_READER *r,uint32_t offset,int count)
{
    int i;
    if (count<0) return 0;
    for (i=0;i<count;++i,offset+=sizeof(NAV_EDGE_DATA))
        if (!NavClaim(r,offset,sizeof(NAV_EDGE_DATA),NAV_EDGE) ||
            !NAV_REF(r,offset,NAV_EDGE_DATA,neighbour,1,sizeof(NAV_LEAF_DATA),NAV_TREE)) return 0;
    return 1;
}

static int NavTree(NAV_READER *r,uint32_t region_offset,const NAV_REGION_DATA *region)
{
    size_t count=0;
    int leaves=0,result=0;
    unsigned char *keys=NULL;
    if (!NAV_OPTIONAL(r,region_offset,NAV_REGION_DATA,poly_tree,sizeof(NAV_LEAF_DATA),NAV_TREE)) return 0;
    if (!region->poly_tree) return region->n_polys==0;
    if (region->n_polys) {
        keys=calloc((size_t)region->n_polys,1);
        if (!keys) return 0;
    }
    r->stack[count++]=region->poly_tree;
    while (count) {
        uint32_t offset=r->stack[--count];
        NAV_LEAF_DATA node;
        if (!NavClaim(r,offset,sizeof(node),NAV_TREE)) goto done;
        memcpy(&node,r->data+offset,sizeof(node));
        if (!NAV_OPTIONAL(r,offset,NAV_LEAF_DATA,field00,1,0) ||
            !NAV_OPTIONAL(r,offset,NAV_LEAF_DATA,left,sizeof(node),NAV_TREE) ||
            !NAV_OPTIONAL(r,offset,NAV_LEAF_DATA,right,sizeof(node),NAV_TREE) ||
            !NAV_OPTIONAL(r,offset,NAV_LEAF_DATA,plane,sizeof(NAV_PLANE_DATA),NAV_PLANE)) goto done;
        if (node.plane) {
            if (r->objects[node.plane/4]!=NAV_PLANE &&
                !NavClaim(r,node.plane,sizeof(NAV_PLANE_DATA),NAV_PLANE)) goto done;
        } else {
            if (node.n_edges<0 || node.n_back_edges<0 ||
                !NAV_REF(r,offset,NAV_LEAF_DATA,edges,node.n_edges,sizeof(NAV_EDGE_DATA),NAV_EDGE) ||
                !NAV_REF(r,offset,NAV_LEAF_DATA,back_edges,node.n_back_edges,sizeof(NAV_EDGE_DATA),NAV_EDGE) ||
                !NavEdges(r,node.edges,node.n_edges) || !NavEdges(r,node.back_edges,node.n_back_edges) ||
                !NAV_OPTIONAL(r,offset,NAV_LEAF_DATA,owner,sizeof(NAV_REGION_DATA),NAV_REGION)) goto done;
            if (node.owner && node.owner!=region_offset) goto done;
            if (region->n_polys) {
                if (node.owner!=region_offset || node.key<0 || node.key>=region->n_polys || keys[node.key]) goto done;
                keys[node.key]=1;
                ++leaves;
            }
        }
        if (count+(node.left!=0)+(node.right!=0)>r->stack_capacity) goto done;
        if (node.right) r->stack[count++]=node.right;
        if (node.left) r->stack[count++]=node.left;
    }
    result=leaves==region->n_polys;
done:
    free(keys);
    return result;
}

static int NavRegion(NAV_READER *r,uint32_t offset)
{
    NAV_REGION_DATA region;
    int i,distances;
    if (!NavClaim(r,offset,sizeof(region),NAV_REGION)) return 0;
    memcpy(&region,r->data+offset,sizeof(region));
    if (region.n_polys<0 || region.n_polys>32768 || region.n_pairs<0) return 0;
    distances=COL_PairCount(region.n_polys);
    if (!NAV_REF(r,offset,NAV_REGION_DATA,dist_table,distances,sizeof(float),NAV_DISTANCE) ||
        !NAV_REF(r,offset,NAV_REGION_DATA,pairs,region.n_pairs,sizeof(NAV_PAIR_DATA),NAV_PAIR) ||
        !NAV_OPTIONAL(r,offset,NAV_REGION_DATA,field38,1,0)) return 0;
    for (i=0;i<distances;++i) {
        uint32_t position=region.dist_table+i*sizeof(float);
        if (r->objects[position/4]!=NAV_DISTANCE && !NavClaim(r,position,sizeof(float),NAV_DISTANCE)) return 0;
    }
    for (i=0;i<region.n_pairs;++i) {
        uint32_t position=region.pairs+i*sizeof(NAV_PAIR_DATA);
        if (!NavClaim(r,position,sizeof(NAV_PAIR_DATA),NAV_PAIR) ||
            !NAV_OPTIONAL(r,position,NAV_PAIR_DATA,a,1,0) ||
            !NAV_OPTIONAL(r,position,NAV_PAIR_DATA,b,1,0)) return 0;
    }
    return NavTree(r,offset,&region);
}

static int NavLevel(NAV_READER *r)
{
    NAV_HEADER_DATA level;
    int i,j;
    if (!NavClaim(r,0,sizeof(level),NAV_HEADER)) return 0;
    memcpy(&level,r->data,sizeof(level));
    if (level.n_heightbands<0 || level.n_navnodes<0 || level.n_poly_index<0 ||
        !NAV_REF(r,0,NAV_HEADER_DATA,heightbands,level.n_heightbands,sizeof(NAV_BAND_DATA),NAV_BAND) ||
        !NAV_REF(r,0,NAV_HEADER_DATA,navnodes,level.n_navnodes,sizeof(NAV_NODE_DATA),NAV_IDS) ||
        !NAV_REF(r,0,NAV_HEADER_DATA,poly_index,level.n_poly_index,sizeof(NAV_INDEX_DATA),NAV_INDEX)) return 0;
    for (i=0;i<level.n_heightbands;++i) {
        uint32_t offset=level.heightbands+i*sizeof(NAV_BAND_DATA);
        NAV_BAND_DATA band;
        if (!NavClaim(r,offset,sizeof(band),NAV_BAND)) return 0;
        memcpy(&band,r->data+offset,sizeof(band));
        if (band.n_nodes<0 || !NAV_REF(r,offset,NAV_BAND_DATA,nodes,band.n_nodes,sizeof(NAV_REGION_DATA),NAV_REGION)) return 0;
        for (j=0;j<band.n_nodes;++j)
            if (!NavRegion(r,band.nodes+j*sizeof(NAV_REGION_DATA))) return 0;
    }
    for (i=0;i<level.n_navnodes;++i) {
        uint32_t offset=level.navnodes+i*sizeof(NAV_NODE_DATA),k;
        NAV_NODE_DATA node;
        if (!NavClaim(r,offset,sizeof(node),NAV_IDS)) return 0;
        memcpy(&node,r->data+offset,sizeof(node));
        if (node.n_polys<0 || node.n_polys>COL_NAV_POLY_CAPACITY ||
            !NAV_REF(r,offset,NAV_NODE_DATA,subnodes,node.n_subnodes,sizeof(uint32_t),NAV_POINTER)) return 0;
        for (k=0;k<node.n_subnodes;++k) {
            uint32_t position=node.subnodes+k*sizeof(uint32_t);
            if (!NavClaim(r,position,sizeof(uint32_t),NAV_POINTER) ||
                !NavRef(r,position,1,sizeof(NAV_EDGE_DATA),NAV_EDGE)) return 0;
        }
    }
    for (i=0;i<level.n_poly_index;++i) {
        uint32_t offset=level.poly_index+i*sizeof(NAV_INDEX_DATA);
        NAV_INDEX_DATA index;
        if (!NavClaim(r,offset,sizeof(index),NAV_INDEX)) return 0;
        memcpy(&index,r->data+offset,sizeof(index));
        if (index.count<0 || !NAV_REF(r,offset,NAV_INDEX_DATA,nodes,index.count,sizeof(uint32_t),NAV_POINTER)) return 0;
        for (j=0;j<index.count;++j) {
            uint32_t position=index.nodes+j*sizeof(uint32_t);
            if (!NavClaim(r,position,sizeof(uint32_t),NAV_POINTER) ||
                !NavRef(r,position,1,sizeof(NAV_NODE_DATA),NAV_IDS)) return 0;
        }
    }
    return 1;
}

static int NavCheck(NAV_READER *r)
{
    size_t i;
    for (i=0;i<r->size/4;++i) {
        int kind=r->references[i]&~NAV_FIXUP;
        if (kind) {
            uint32_t target=NavWord(r,i*4);
            if (!target || r->objects[target/4]!=kind) return 0;
        }
        if (r->objects[i]==NAV_EDGE) {
            NAV_EDGE_DATA edge;
            NAV_LEAF_DATA target;
            NAV_REGION_DATA owner;
            memcpy(&edge,r->data+i*4,sizeof(edge));
            if (!edge.neighbour || r->objects[edge.neighbour/4]!=NAV_TREE) return 0;
            memcpy(&target,r->data+edge.neighbour,sizeof(target));
            if (target.plane || !target.owner || r->objects[target.owner/4]!=NAV_REGION) return 0;
            memcpy(&owner,r->data+target.owner,sizeof(owner));
            if (target.key<0 || target.key>=owner.n_polys) return 0;
        }
    }
    for (i=0;i<r->size/4;++i) if (r->objects[i]==NAV_TREE) {
        NAV_LEAF_DATA node;
        int j;
        memcpy(&node,r->data+i*4,sizeof(node));
        if (node.plane) continue;
        for (j=0;j<node.n_edges;++j) {
            NAV_EDGE_DATA edge;
            NAV_LEAF_DATA target;
            memcpy(&edge,r->data+node.edges+j*sizeof(edge),sizeof(edge));
            memcpy(&target,r->data+edge.neighbour,sizeof(target));
            if (target.owner!=node.owner) return 0;
        }
    }
    return 1;
}

static void *NavResolve(const NAV_READER *r,void *allocation,uint32_t offset)
{
    if (!offset || (offset&3) || offset>=r->size || !r->map[offset/4]) return NULL;
    return (unsigned char *)allocation+r->map[offset/4];
}

static COL_NAV_REFERENCE NavUnknown(const NAV_READER *r,void *allocation,uint32_t offset)
{
    COL_NAV_REFERENCE reference={NavResolve(r,allocation,offset),offset};
    return reference;
}

static void NavDecode(NAV_READER *r,COL_LEVEL_RESOURCE *resource)
{
    size_t i;
    for (i=0;i<r->size/4;++i) {
        void *output=(unsigned char *)resource+r->map[i];
        const void *input=r->data+i*4;
#define P(field) NavResolve(r,resource,p.field)
#define U(field) NavUnknown(r,resource,p.field)
        switch (r->objects[i]) {
        case NAV_HEADER: {
            NAV_HEADER_DATA p;COL_LEVEL_HDR *n=output;memcpy(&p,input,sizeof(p));
            n->n_heightbands=p.n_heightbands;n->n_navnodes=p.n_navnodes;n->n_poly_index=p.n_poly_index;
            n->heightbands=P(heightbands);n->navnodes=P(navnodes);n->poly_index=P(poly_index);
            resource->level=n;break;
        }
        case NAV_BAND: {
            NAV_BAND_DATA p;COL_HEIGHTBAND *n=output;memcpy(&p,input,sizeof(p));
            n->min_y=p.min_y;n->n_nodes=p.n_nodes;n->nodes=P(nodes);break;
        }
        case NAV_REGION: {
            NAV_REGION_DATA p;COL_NAVREGION *n=output;memcpy(&p,input,sizeof(p));
            n->min_x=p.min_x;n->min_z=p.min_z;n->max_x=p.max_x;n->max_z=p.max_z;
            n->poly_tree=P(poly_tree);n->n_polys=p.n_polys;n->dist_table=P(dist_table);
            n->n_pairs=p.n_pairs;n->pairs=P(pairs);n->field38=U(field38);break;
        }
        case NAV_TREE: {
            NAV_LEAF_DATA p;COL_LEAFNODE *n=output;memcpy(&p,input,sizeof(p));
            n->field00=U(field00);n->left=P(left);n->right=P(right);n->plane=P(plane);
            n->key=p.key;n->flags=p.flags;
            if (!p.plane) {
                n->n_edges=p.n_edges;n->n_back_edges=p.n_back_edges;
                n->edges=P(edges);n->back_edges=P(back_edges);n->owner=P(owner);
            }
            break;
        }
        case NAV_EDGE: {
            NAV_EDGE_DATA p;COL_LEAFEDGE *n=output;memcpy(&p,input,sizeof(p));
            n->neighbour=P(neighbour);n->dist=p.dist;n->flags=p.flags;break;
        }
        case NAV_PLANE: {
            NAV_PLANE_DATA p;COL_HBAND_PLANE *n=output;memcpy(&p,input,sizeof(p));
            n->point_x=p.point_x;n->point_z=p.point_z;n->grad_x=p.grad_x;n->grad_y=p.grad_y;n->grad_z=p.grad_z;break;
        }
        case NAV_PAIR: {
            NAV_PAIR_DATA p;COL_HBAND_PAIR *n=output;memcpy(&p,input,sizeof(p));n->a=U(a);n->b=U(b);break;
        }
        case NAV_IDS: {
            NAV_NODE_DATA p;COL_NAVNODE *n=output;memcpy(&p,input,sizeof(p));
            n->n_subnodes=p.n_subnodes;n->subnodes=P(subnodes);n->n_polys=p.n_polys;
            memcpy(n->poly_ids,p.poly_ids,sizeof(p.poly_ids));n->visited_mask=p.visited_mask;break;
        }
        case NAV_INDEX: {
            NAV_INDEX_DATA p;COL_POLY_INDEX *n=output;memcpy(&p,input,sizeof(p));
            n->poly_id=p.poly_id;n->count=p.count;n->nodes=P(nodes);break;
        }
        case NAV_POINTER: {
            void *target=NavResolve(r,resource,NavWord(r,i*4));
            if ((r->references[i]&~NAV_FIXUP)==NAV_EDGE) *(COL_LEAFEDGE **)output=target;
            else *(COL_NAVNODE **)output=target;
            break;
        }
        case NAV_DISTANCE: memcpy(output,input,sizeof(float));break;
        }
#undef U
#undef P
    }
}

COL_LEVEL_RESOURCE *COL_ImportLevel(const void *data,size_t size)
{
    static const size_t strides[]={0,sizeof(COL_LEVEL_HDR),sizeof(COL_HEIGHTBAND),
        sizeof(COL_NAVREGION),sizeof(COL_LEAFNODE),sizeof(COL_LEAFEDGE),sizeof(COL_HBAND_PLANE),
        sizeof(COL_HBAND_PAIR),sizeof(COL_NAVNODE),sizeof(COL_POLY_INDEX),sizeof(void *),sizeof(float)};
    NAV_READER r={0};
    COL_LEVEL_RESOURCE *resource=NULL;
    size_t words,i,total;
    int kind;
    if (!data || size<sizeof(NAV_HEADER_DATA) || size>INT_MAX) return NULL;
    words=(size+3)/4;r.data=data;r.size=size;
    r.objects=calloc(words,1);r.references=calloc(words,1);r.map=calloc(words,sizeof(*r.map));
    r.stack_capacity=size/sizeof(NAV_LEAF_DATA)+1;
    r.stack=malloc(r.stack_capacity*sizeof(*r.stack));
    if (!r.objects || !r.references || !r.map || !r.stack || !NavLevel(&r) || !NavCheck(&r)) goto done;
    total=(sizeof(*resource)+15)&~(size_t)15;
    for (kind=NAV_HEADER;kind<=NAV_DISTANCE;++kind) {
        if (total>UINT_MAX-15) goto done;
        total=(total+15)&~(size_t)15;
        for (i=0;i<size/4;++i) if (r.objects[i]==kind) {
            if (total>UINT_MAX-strides[kind]) goto done;
            r.map[i]=(uint32_t)total;total+=strides[kind];
        }
    }
    resource=MEM_Alloc((u_int)total,2,16);
    if (!resource) goto done;
    memset(resource,0,total);resource->references=1;resource->source=data;resource->source_size=size;
    NavDecode(&r,resource);MEM_LockBlock(resource);
done:
    free(r.stack);free(r.map);free(r.references);free(r.objects);
    return resource;
}

void COL_RetainLevel(COL_LEVEL_RESOURCE *resource)
{
    if (resource) ++resource->references;
}

void COL_ReleaseLevel(COL_LEVEL_RESOURCE *resource)
{
    if (resource && --resource->references==0) {
        MEM_UnlockBlock(resource);MEM_Free(resource);
    }
}

COL_LEVEL_HDR *COL_LevelData(COL_LEVEL_RESOURCE *resource)
{
    return resource?resource->level:NULL;
}

void COL_SetCurrentLevelResource(COL_LEVEL_RESOURCE *resource)
{
    COL_LEVEL_RESOURCE *previous=CurrentLevel;
    COL_RetainLevel(resource);CurrentLevel=resource;COL_ReleaseLevel(previous);
}

COL_LEVEL_HDR *COL_GetCurrentLevelBase(void)
{
    return COL_LevelData(CurrentLevel);
}

void COL_ClearCurrentLevelBase(void)
{
    COL_SetCurrentLevelResource(NULL);
}

int COL_LoadLevelData(const void *data,size_t size)
{
    COL_LEVEL_RESOURCE *resource=COL_ImportLevel(data,size);
    if (!resource) return 0;
    COL_SetCurrentLevelResource(resource);COL_ReleaseLevel(resource);
    return 1;
}

static void LevelRetain(void *resource) { COL_RetainLevel(resource); }
static void LevelRelease(void *resource) { COL_ReleaseLevel(resource); }
static void LevelSelect(void *resource) { COL_SetCurrentLevelResource(resource); }

int COL_LoadLevelResource(const void *data,u_int id,int mode,u_int size,FS_RESOURCE_OWNER *owner)
{
    COL_LEVEL_RESOURCE *resource=NULL;
    if (mode==3 || (id&0x80000000U)) {
        resource=FS_GetResourceAttachment(id);
        if (resource && resource->source==data && resource->source_size==size) COL_RetainLevel(resource);
        else resource=NULL;
    }
    if (!resource) resource=COL_ImportLevel(data,size);
    if (!resource) return -1;
    *owner=(FS_RESOURCE_OWNER){resource,LevelRetain,LevelRelease};
    return 1;
}

COL_LEVEL_RESOURCE *COL_GetLevelResource(u_int key)
{
    FS_RESOURCE packed;
    COL_LEVEL_RESOURCE *resource;
    if (((key>>24)&0x7fU)!=COL_LEVEL_FIXUP_RESID) return NULL;
    resource=FS_GetResourceAttachment(key);
    if (resource) return resource;
    packed=FS_GetResource(key);resource=COL_ImportLevel(packed.data,packed.size);
    if (!resource) return NULL;
    if (FS_SetResourceAttachment(key,packed.data,resource,LevelRelease)<0) {
        COL_ReleaseLevel(resource);return NULL;
    }
    return resource;
}

void COL_InitLevelFixupCallback(void)
{
    COL_ClearCurrentLevelBase();
    FS_RegisterSelectingOwnedLoader(COL_LEVEL_FIXUP_RESID,COL_LoadLevelResource,LevelSelect);
}
