#include "cloth_presets.h"

static MGS00_CLOTH_PRESET const Presets[ MGS00_CLOTH_PRESET_COUNT ] = {
	{ 0.00025F, 0.1F, 0.001F, 5.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 1.0F, 0.001F, 4.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.5F, 0.001F, 5.0F, 0.3F, -3000, 0.95F, 0.0F },
	{ 0.00025F, 0.3F, 0.001F, 5.0F, 0.3F, -3000, 0.84999996F, 0.0F },
	{ 0.00025F, 0.1F, 0.001F, 3.0F, 0.3F, -3000, 0.0F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 3.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 3.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 3.0F, 0.3F, -100, 0.79999995F, 0.0F },
	{ 0.00025F, 0.05F, 0.002F, 5.0F, 0.3F, -100, 0.9F, 0.29999998F },
	{ 0.00025F, 0.05F, 0.001F, 8.0F, 0.3F, -3000, 1.0F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.9F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.2F, 0.001F, 1.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.1F, 0.001F, 5.0F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.1F, 0.001F, 3.0F, 0.3F, 10, 0.79999995F, 0.0F },
	{ 0.00025F, 0.1F, 0.001F, 2.0F, 0.3F, 50, 0.9F, 0.0F },
	{ 0.001F, 0.1F, 0.1F, 5e+01F, 0.3F, -3000, 0.79999995F, 0.0F },
	{ 0.00025F, 0.025F, 0.001F, 3.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.0F, 0.1F, 0.001F, 3.0F, 0.3F, -3000, 1.0F, 0.0F },
	{ 0.00025F, 0.1F, 0.0069999998F, 0.5F, 0.3F, 100, 0.29999998F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.1F, 0.001F, 5.0F, 0.3F, -3000, 0.79999995F, 0.95F },
	{ 0.00025F, 0.025F, 0.001F, 3.0F, 0.3F, -3000, 0.9F, 0.0F },
	{ 0.00025F, 0.05F, 0.001F, 5.0F, 0.3F, -3000, 0.5F, 0.0F },
	{ 0.00025F, 0.5F, 0.001F, 3.0F, 0.3F, -3000, 0.79999995F, 0.5F },
} ;

static u_char const CollisionJoints0[] = { 2, 11, 12 } ;
static u_char const CollisionJoints5[] = { 13, 14, 17, 18 } ;
static u_char const CollisionJoints6[] = { 2, 3, 4, 5, 13 } ;
static u_char const CollisionJoints7[] = { 2, 7, 8, 9, 17 } ;
static u_char const CollisionJoints8[] = { 11, 12 } ;
static u_char const CollisionJoints9[] = { 3, 7, 11, 12 } ;
static u_char const CollisionJoints10[] = { 0, 13, 17 } ;
static u_char const CollisionJoints11[] = { 0, 15, 16, 19, 20 } ;
static u_char const CollisionJoints12[] = { 2, 11 } ;
static u_char const CollisionJoints15[] = { 2, 11 } ;
static u_char const CollisionJoints17[] = { 11, 12 } ;
static u_char const CollisionJoints18[] = { 2, 11, 3, 7 } ;

static MGS00_CLOTH_JOINT_MAPPING const JointMapping[] = {
	{ 1, 15 },
	{ 2, 19 },
} ;

static MGS00_CLOTH_VERTEX_SCALE const VertexYScale[] = {
	{ 13, 0.9F },
	{ 14, 0.9F },
	{ 17, 0.9F },
	{ 18, 0.9F },
	{ 19, 0.7F },
	{ 20, 0.7F },
	{ 25, 0.3F },
	{ 26, 0.3F },
	{ -1, 0.0F },
} ;

static MGS00_CLOTH_ATTACHMENT const Attachments[ MGS00_CLOTH_ATTACHMENT_COUNT ] = {
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 4, CollisionJoints5, 2, JointMapping, NULL },
	{ 5, CollisionJoints6, 2, JointMapping, NULL },
	{ 5, CollisionJoints7, 2, JointMapping, NULL },
	{ 2, CollisionJoints8, 2, JointMapping, NULL },
	{ 4, CollisionJoints9, 2, JointMapping, NULL },
	{ 3, CollisionJoints10, 2, JointMapping, NULL },
	{ 5, CollisionJoints11, 2, JointMapping, VertexYScale },
	{ 2, CollisionJoints12, 2, JointMapping, NULL },
	{ 2, CollisionJoints12, 2, JointMapping, NULL },
	{ 2, CollisionJoints12, 2, JointMapping, NULL },
	{ 2, CollisionJoints15, 2, JointMapping, NULL },
	{ 3, CollisionJoints0, 2, JointMapping, NULL },
	{ 2, CollisionJoints17, 2, JointMapping, NULL },
	{ 4, CollisionJoints18, 2, JointMapping, NULL },
	{ 255, NULL, 2, JointMapping, NULL },
} ;

static MGS00_CLOTH_LIGHT_ADJUSTMENT const Lighting[ MGS00_CLOTH_LIGHTING_COUNT ] = {
	{ 0.0F, 1.0F },
	{ 0.020833334F, 0.9791667F },
	{ 0.041666668F, 0.9583333F },
	{ 0.0625F, 0.9375F },
	{ 0.083333336F, 0.9166667F },
	{ 0.16666667F, 0.8333333F },
	{ 0.25F, 0.75F },
	{ 0.33333334F, 0.6666667F },
	{ 0.41666666F, 0.5833333F },
	{ 0.5F, 0.5F },
	{ 0.5833333F, 0.41666666F },
	{ 0.6666667F, 0.33333334F },
	{ 0.75F, 0.25F },
	{ 0.8333333F, 0.16666667F },
	{ 0.9166667F, 0.083333336F },
	{ 1.0F, 0.0F },
} ;

FMATRIX const MGS00_ClothIdentity = { .m = {
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F },
} } ;

MGS00_CLOTH_PRESET const *MGS00_ClothPreset( int index )
{
	if( index < 0 || index >= MGS00_CLOTH_PRESET_COUNT ) return NULL ;
	return &Presets[ index ] ;
}

MGS00_CLOTH_ATTACHMENT const *MGS00_ClothAttachment( int index )
{
	if( index < 0 || index >= MGS00_CLOTH_ATTACHMENT_COUNT ) return NULL ;
	return &Attachments[ index ] ;
}

MGS00_CLOTH_LIGHT_ADJUSTMENT const *MGS00_ClothLightAdjustment( int index )
{
	if( index < 0 || index >= MGS00_CLOTH_LIGHTING_COUNT ) return NULL ;
	return &Lighting[ index ] ;
}
