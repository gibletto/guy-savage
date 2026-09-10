#ifndef HZ2_DATA_H
#define HZ2_DATA_H

#include <stdint.h>

typedef struct {
    uint16_t has_planes, n_index_a, n_planes;
    uint16_t grid_dim_x, grid_dim_y, grid_dim_z;
    int32_t grid_row_pitch;
    float bounds_min[3], bounds_max[3], extent[3];
    float cell_size_x, cell_size_y, cell_size_z;
    uint32_t reserved40[2];
    uint32_t planes, index_a;
} HZ2_HEADER;

typedef struct {
    float min_point[3];
    uint32_t child_b_src;
    float max_point[3];
    uint32_t child_a_src;
    uint32_t child_a, child_b, parent, flags2, mask;
    int16_t plane_index;
    uint16_t n_ptree;
    uint32_t ptree;
    uint16_t damage, durability;
    uint8_t break_flags, reserved41;
    uint16_t break_index;
    uint32_t id, joint_id, group_key;
    uint32_t reserved50[4];
    uint32_t material, anim_model, next, break_from, link_owner;
    uint32_t extra_links[15];
    float transform[4][4];
} HZ2_PLANE;

typedef HZ2_PLANE HZD_NODE_DATA;

typedef struct {
    uint32_t mask, owner, reserved08, flags;
    float vertices[4][4];
    float normal[4];
} HZ2_POLYGON;

typedef char HZ2_HEADER_size_check[sizeof(HZ2_HEADER) == 0x50 ? 1 : -1];
typedef char HZ2_PLANE_size_check[sizeof(HZ2_PLANE) == 0xf0 ? 1 : -1];
typedef char HZ2_POLYGON_size_check[sizeof(HZ2_POLYGON) == 0x60 ? 1 : -1];

#endif
