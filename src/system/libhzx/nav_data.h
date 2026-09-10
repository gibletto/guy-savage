#ifndef NAV_DATA_H
#define NAV_DATA_H

#include <stdint.h>

typedef struct { uint32_t a, b; int32_t reserved08[2]; } NAV_PAIR_DATA;
typedef struct {
    float point_x, point_z;
    uint8_t reserved08[8];
    float grad_x, grad_y, grad_z;
} NAV_PLANE_DATA;
typedef struct {
    uint32_t field00, left, right, plane;
    uint8_t reserved10[16];
    int16_t key;
    uint16_t flags;
    int16_t n_edges, n_back_edges;
    uint32_t edges, back_edges, owner;
} NAV_LEAF_DATA;
typedef struct {
    uint8_t reserved00[32];
    uint32_t neighbour;
    int16_t dist, reserved26;
    uint32_t flags;
    uint8_t reserved2c[4];
} NAV_EDGE_DATA;
typedef struct {
    float min_x, reserved04, min_z, reserved0c;
    float max_x, reserved14, max_z, reserved1c;
    uint32_t poly_tree;
    int32_t n_polys;
    uint32_t dist_table;
    int32_t n_pairs;
    uint32_t pairs;
    int32_t reserved34;
    uint32_t field38;
    int32_t reserved3c;
} NAV_REGION_DATA;
typedef struct { float min_y, reserved04; int32_t n_nodes; uint32_t nodes; } NAV_BAND_DATA;
typedef struct {
    uint32_t n_subnodes, subnodes;
    int32_t n_polys, poly_ids[4];
    uint32_t visited_mask;
} NAV_NODE_DATA;
typedef struct { int32_t poly_id, count; uint32_t nodes; int32_t reserved0c; } NAV_INDEX_DATA;
typedef struct {
    int32_t reserved00[2], n_heightbands;
    uint32_t heightbands;
    int32_t n_poly_index, n_navnodes;
    uint32_t poly_index, navnodes;
} NAV_HEADER_DATA;

typedef char NAV_PAIR_DATA_size[sizeof(NAV_PAIR_DATA)==0x10?1:-1];
typedef char NAV_PLANE_DATA_size[sizeof(NAV_PLANE_DATA)==0x1c?1:-1];
typedef char NAV_LEAF_DATA_size[sizeof(NAV_LEAF_DATA)==0x34?1:-1];
typedef char NAV_EDGE_DATA_size[sizeof(NAV_EDGE_DATA)==0x30?1:-1];
typedef char NAV_REGION_DATA_size[sizeof(NAV_REGION_DATA)==0x40?1:-1];
typedef char NAV_BAND_DATA_size[sizeof(NAV_BAND_DATA)==0x10?1:-1];
typedef char NAV_NODE_DATA_size[sizeof(NAV_NODE_DATA)==0x20?1:-1];
typedef char NAV_INDEX_DATA_size[sizeof(NAV_INDEX_DATA)==0x10?1:-1];
typedef char NAV_HEADER_DATA_size[sizeof(NAV_HEADER_DATA)==0x20?1:-1];

#endif
