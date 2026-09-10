#ifndef GUY_SAVAGE_NATIVE_DISPLAY_H
#define GUY_SAVAGE_NATIVE_DISPLAY_H

static inline float GS_NativeDisplayAspectScale( unsigned int width,
	unsigned int height )
{
	if( width == 0 || height == 0 ) return 1.0F;
	return ( 4.0F * ( float )height ) / ( 3.0F * ( float )width );
}

static inline void GS_NativeDisplayScaleProjection( float matrix[ 4 ][ 4 ],
	float scale )
{
	int row;
	for( row = 0; row < 4; row++ ) matrix[ row ][ 0 ] *= scale;
}

static inline int GS_NativeDisplayStartPressed( int enter, int alt,
	int *suppressed )
{
	*suppressed = enter && ( alt || *suppressed );
	return enter && !*suppressed;
}

#ifdef __cplusplus
extern "C" {
#endif
void GS_NativeDisplaySetSize( unsigned int width, unsigned int height );
void GS_NativeDisplayBeginFrame( void );
float GS_NativeDisplayScaleX( void );
#ifdef __cplusplus
}
#endif
#endif
