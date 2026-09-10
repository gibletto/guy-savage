#include "mgs_type.h"
#include "libhzx.h"

void *COL_HitOctreeScratch;
FVECTOR COL_HitPlaneVec;
FVECTOR *COL_HitResultOut;
float COL_HitDistance;
COL_POLY *COL_HitPoly;
FVECTOR *COL_QueryLine;

#define COL_MASK_RAYCAST_ONLY	0x08000000

#define COL_GRID_MAX_STEPS		256
#define COL_DDA_EPSILON			1e-06f
#define COL_DDA_STEP_Z_ALT		3

static void	col_MinVec( FVECTOR *out, FVECTOR *a, FVECTOR *b ) ;
static void	col_MaxVec( FVECTOR *out, FVECTOR *a, FVECTOR *b ) ;
static int	col_TestPolyVU0( FVECTOR *line, COL_POLY *poly, FVECTOR *hitPoint, float *hitDist ) ;
static int	col_TestGridPoly( FVECTOR *line, COL_POLY *poly, u_int mask, u_int layerMask,
			float cellMinX, float cellMinY, float cellMinZ,
			float cellMaxX, float cellMaxY, float cellMaxZ,
			float *bestDist, COL_POLY **bestPoly ) ;
static void	col_TransformMoverPoint( FVECTOR *out, FVECTOR *in, COL_MOVER *mover ) ;
static void	col_InverseTransformPoint( FVECTOR *out, FVECTOR *in, COL_MOVER *mover ) ;
static void	col_InverseTransformNormal( FVECTOR *out, FVECTOR *in, COL_MOVER *mover ) ;

static inline __attribute__(( always_inline )) float col_raycast_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

static void col_MinVec( FVECTOR *out, FVECTOR *a, FVECTOR *b )
{
	out->vx = ( a->vx < b->vx ) ? a->vx : b->vx;
	out->vy = ( a->vy < b->vy ) ? a->vy : b->vy;
	out->vz = ( a->vz < b->vz ) ? a->vz : b->vz;
	out->vw = ( a->vw < b->vw ) ? a->vw : b->vw;
}

static void col_MaxVec( FVECTOR *out, FVECTOR *a, FVECTOR *b )
{
	out->vx = ( a->vx > b->vx ) ? a->vx : b->vx;
	out->vy = ( a->vy > b->vy ) ? a->vy : b->vy;
	out->vz = ( a->vz > b->vz ) ? a->vz : b->vz;
	out->vw = ( a->vw > b->vw ) ? a->vw : b->vw;
}

static int col_TestPolyVU0( FVECTOR *line, COL_POLY *poly, FVECTOR *hitPoint, float *hitDist )
{
	u_int	polyType;
	int	inside;
	float	behind;

	FVECTOR const *vertices ;
	FVECTOR const *start, *end ;
	float d0, d1, denominator, t ;
	float pointA, pointB, startA, startB, edgeA, edgeB, cross ;
	int axisA, axisB ;
	int count, i ;

	d0 = ( line[0].vx - poly->vertices[ 0 ].vx ) * poly->normal.vx +
		( line[0].vy - poly->vertices[ 0 ].vy ) * poly->normal.vy +
		( line[0].vz - poly->vertices[ 0 ].vz ) * poly->normal.vz ;
	d1 = ( line[1].vx - poly->vertices[ 0 ].vx ) * poly->normal.vx +
		( line[1].vy - poly->vertices[ 0 ].vy ) * poly->normal.vy +
		( line[1].vz - poly->vertices[ 0 ].vz ) * poly->normal.vz ;

	behind = d0 * d1 ;
	if( behind >= 0.0f ) return 0 ;

	denominator = d0 - d1 ;
	if( denominator == 0.0f ) return 0 ;
	t = d0 / denominator ;
	hitPoint->vx = line[0].vx + line[2].vx * t ;
	hitPoint->vy = line[0].vy + line[2].vy * t ;
	hitPoint->vz = line[0].vz + line[2].vz * t ;
	hitPoint->vw = line[0].vw + line[2].vw * t ;

	polyType = ( poly->flags & COL_POLY_TYPE_MASK ) >>
		COL_POLY_TYPE_SHIFT ;
	if( polyType == 3 ) polyType = 0 ;
	if( polyType == 1 ){
		axisA = 1 ;
		axisB = 2 ;
	}else if( polyType == 2 ){
		axisA = 2 ;
		axisB = 0 ;
	}else{
		axisA = 0 ;
		axisB = 1 ;
	}
	pointA = ( ( float const * )hitPoint )[ axisA ] ;
	pointB = ( ( float const * )hitPoint )[ axisB ] ;
	vertices = &poly->vertices[ 0 ] ;
	count = ( poly->flags & COL_POLY_TRIANGLE ) ? 3 : 4 ;
	inside = 1 ;
	for( i = 0 ; i < count ; i++ ){
		start = &vertices[ i ] ;
		end = &vertices[ i + 1 == count ? 0 : i + 1 ] ;
		startA = ( ( float const * )start )[ axisA ] ;
		startB = ( ( float const * )start )[ axisB ] ;
		edgeA = startA - ( ( float const * )end )[ axisA ] ;
		edgeB = startB - ( ( float const * )end )[ axisB ] ;
		cross = edgeB * ( startA - pointA ) -
			edgeA * ( startB - pointB ) ;
		if( cross > 0.0f ){
			inside = 0 ;
			break ;
		}
	}
	if( inside == 0 ) return 0 ;
	*hitDist = t ;
	return 1 ;
}

static int col_TestGridPoly( FVECTOR *line, COL_POLY *poly, u_int mask, u_int layerMask,
	float cellMinX, float cellMinY, float cellMinZ,
	float cellMaxX, float cellMaxY, float cellMaxZ,
	float *bestDist, COL_POLY **bestPoly )
{
	FVECTOR	hitPoint;
	float	hitDist;

	if( ( poly->mask & mask ) != 0 || ( poly->flags & layerMask ) == 0 ){
		return 0;
	}
	if( !col_TestPolyVU0( line, poly, &hitPoint, &hitDist ) || *bestDist <= hitDist ){
		return 0;
	}
	if( hitPoint.vx < cellMinX || cellMaxX < hitPoint.vx ||
	    hitPoint.vy < cellMinY || cellMaxY < hitPoint.vy ||
	    hitPoint.vz < cellMinZ || cellMaxZ < hitPoint.vz ){
		return 0;
	}

	if( COL_HitResultOut != NULL ){
		*COL_HitResultOut = hitPoint;
	}
	*bestDist = hitDist;
	*bestPoly = poly;
	return 1;
}

static void col_TransformMoverPoint( FVECTOR *out, FVECTOR *in, COL_MOVER *mover )
{
	float	x, y, z;

	x = in->vx;
	y = in->vy;
	z = in->vz;

	out->vx = x * mover->inverse.row[ 0 ].vx + y * mover->inverse.row[ 1 ].vx + z * mover->inverse.row[ 2 ].vx + mover->inverse.row[ 3 ].vx;
	out->vy = x * mover->inverse.row[ 0 ].vy + y * mover->inverse.row[ 1 ].vy + z * mover->inverse.row[ 2 ].vy + mover->inverse.row[ 3 ].vy;
	out->vz = x * mover->inverse.row[ 0 ].vz + y * mover->inverse.row[ 1 ].vz + z * mover->inverse.row[ 2 ].vz + mover->inverse.row[ 3 ].vz;

	out->vw = mover->inverse.row[ 3 ].vw;
}

static void col_InverseTransformPoint( FVECTOR *out, FVECTOR *in, COL_MOVER *mover )
{
	float	x, y, z;

	x = in->vx;
	y = in->vy;
	z = in->vz;

	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx + z * mover->world.row[ 2 ].vx + mover->world.row[ 3 ].vx;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy + z * mover->world.row[ 2 ].vy + mover->world.row[ 3 ].vy;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz + z * mover->world.row[ 2 ].vz + mover->world.row[ 3 ].vz;

	out->vw = mover->world.row[ 3 ].vw;
}

static void col_InverseTransformNormal( FVECTOR *out, FVECTOR *in, COL_MOVER *mover )
{
	float	x, y, z;

	x = in->vx;
	y = in->vy;
	z = in->vz;

	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx + z * mover->world.row[ 2 ].vx;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy + z * mover->world.row[ 2 ].vy;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz + z * mover->world.row[ 2 ].vz;

	out->vw = mover->world.row[ 0 ].vw;
}

void COL_TestLineVsPolyList( COL_MOVER *owner, COL_HAZNODE *node, float *lineBBox, u_int mask, u_int layerMask )
{
	COL_POLY	*poly;
	u_short		count;
	FVECTOR		hitPoint;
	float		hitDist;

	( void )lineBBox;
	poly = node->ptree;
	count = node->n_ptree;

	while( count != 0 ){
		__builtin_prefetch( poly + 1, 0 );
		if( ( poly->mask & mask ) == 0 && ( poly->flags & layerMask ) != 0 ){
			if( col_TestPolyVU0( COL_QueryLine, poly, &hitPoint, &hitDist ) ){
				if( hitDist < COL_HitDistance ){
					COL_HitOwner = owner;
					COL_HitDistance = hitDist;
					COL_HitPoly = poly;
					if( COL_HitResultOut != NULL ){
						*COL_HitResultOut = hitPoint;
					}
				}
			}
		}
		count--;
		poly++;
	}
}

void COL_TestLineVsOctree( HZD_DEFAULT_NODE *root, u_int mask, float *lineBBox, u_int layerMask )
{
	COL_PLANE_MGR	*box;
	COL_OCTPOLY	*op;
	FVECTOR		hitPoint;
	float		hitDist;

	for( box = root->head; box != NULL; box = box->active_next ){
		if( box->state & COL_OCTNODE_EMPTY ){
			continue;
		}
		if( !( box->bmin[0] <= lineBBox[4] && lineBBox[0] <= box->bmax[0] &&
		       box->bmin[1] <= lineBBox[5] && lineBBox[1] <= box->bmax[1] &&
		       box->bmin[2] <= lineBBox[6] && lineBBox[2] <= box->bmax[2] ) ){
			continue;
		}

		for( op = box->head; op != NULL; op = op->next ){
			if( ( op->local.mask & mask ) == 0 && ( op->local.flags & layerMask ) != 0 ){
				if( col_TestPolyVU0( COL_QueryLine, &op->local, &hitPoint, &hitDist ) ){
					if( hitDist < COL_HitDistance ){
						COL_HitOctreeScratch = op;
						COL_HitDistance = hitDist;
						COL_HitPoly = &op->local;
						if( COL_HitResultOut != NULL ){
							*COL_HitResultOut = hitPoint;
						}
					}
				}
			}
		}
	}
}

void COL_TestLineVsGrid( FVECTOR *line, u_int mask, float *lineBBox, u_int layerMask )
{
	HZD_HDR	*grid;
	int		gridIdx;
	float		invDirX, invDirY, invDirZ;
	int		nx, ny, nz;
	int		cellX, cellY, cellZ;
	float		cellMinX, cellMinY, cellMinZ;
	float		cellMaxX, cellMaxY, cellMaxZ;
	u_short		*cellData;
	int		lastAxis;
	int		steps;
	u_short		flagWord;
	u_short		*idx;
	u_int		i, n;
	int		moverIndex, moverCount;
	COL_POLY	*poly;
	COL_HAZNODE	*node;
	u_short		count;
	int		hitThisCell;
	float		bestDist;
	COL_POLY	*bestPoly;
	float		curX, curY, curZ;
	float		tMaxX, tMaxY, tMaxZ;
	float		stepT;
	int		nextX, nextY, nextZ;
	int		winner;

	invDirX = ( line[2].vx == 0.0f ) ? 0.0f : col_raycast_div( 1.0f, line[2].vx );
	invDirY = ( line[2].vy == 0.0f ) ? 0.0f : col_raycast_div( 1.0f, line[2].vy );
	invDirZ = ( line[2].vz == 0.0f ) ? 0.0f : col_raycast_div( 1.0f, line[2].vz );

	bestDist = FLOAT_MAX;
	bestPoly = COL_HitPoly;

	for( gridIdx = HZD_CurrentHdrCache->count; ; ){
		COL_HitPoly = bestPoly;
		COL_HitDistance = bestDist;

		gridIdx--;
		if( gridIdx < 0 ){
			return;
		}
		grid = HZD_CurrentHdrCache->headers[ gridIdx ];

		if( !( grid->bounds_min[0] <= lineBBox[4] && lineBBox[0] <= grid->bounds_max[0] &&
		       grid->bounds_min[1] <= lineBBox[5] && lineBBox[1] <= grid->bounds_max[1] &&
		       grid->bounds_min[2] <= lineBBox[6] && lineBBox[2] <= grid->bounds_max[2] ) ){
			continue;
		}

		nx = grid->grid_dim_x;
		ny = grid->grid_dim_y;
		nz = grid->grid_dim_z;

		cellX = (int)( ( line[0].vx - grid->bounds_min[0] ) * grid->cell_size_x );
		cellY = (int)( ( line[0].vy - grid->bounds_min[1] ) * grid->cell_size_y );
		cellZ = (int)( ( line[0].vz - grid->bounds_min[2] ) * grid->cell_size_z );

		if( 0 <= cellX && 0 <= cellY && 0 <= cellZ && cellX < nx && cellY < ny && cellZ < nz ){
			cellData = HZD_GridCell( grid, cellX, cellY, cellZ );
		} else {
			cellData = NULL;
		}

		cellMinX = col_raycast_div( (float)cellX * grid->extent[0], (float)nx ) + grid->bounds_min[0];
		cellMinY = col_raycast_div( (float)cellY * grid->extent[1], (float)ny ) + grid->bounds_min[1];
		cellMinZ = col_raycast_div( (float)cellZ * grid->extent[2], (float)nz ) + grid->bounds_min[2];
		cellMaxX = col_raycast_div( (float)( cellX + 1 ) * grid->extent[0], (float)nx ) + grid->bounds_min[0];
		cellMaxY = col_raycast_div( (float)( cellY + 1 ) * grid->extent[1], (float)ny ) + grid->bounds_min[1];
		cellMaxZ = col_raycast_div( (float)( cellZ + 1 ) * grid->extent[2], (float)nz ) + grid->bounds_min[2];

		lastAxis = -1;
		stepT = 0.0f;

		for( steps = COL_GRID_MAX_STEPS; steps >= 0; steps-- ){
			hitThisCell = 0;

			if( cellData != NULL ){
				flagWord = *cellData;
				idx = cellData + 1;

				n = flagWord & 0x7fff;
				for( i = 0; i < n; i++, idx++ ){
					poly = grid->index_a + (short)*idx;
					if( col_TestGridPoly( line, poly, mask, layerMask,
					      cellMinX, cellMinY, cellMinZ, cellMaxX, cellMaxY, cellMaxZ,
					      &bestDist, &bestPoly ) ){
						hitThisCell = 1;
					}
				}

				if( flagWord & 0x8000 ){
					moverCount = (short)*idx;
					idx++;
					if( moverCount > 0 ){
						for( moverIndex = 0; moverIndex < moverCount; moverIndex++, idx++ ){
							node = grid->planes + (short)*idx;
							if( node->flags2 & COL_NODE_DISABLED ){
								continue;
							}
							poly = node->ptree;
							for( count = node->n_ptree; count != 0; count--, poly++ ){
								if( col_TestGridPoly( line, poly, mask, layerMask,
								      cellMinX, cellMinY, cellMinZ, cellMaxX, cellMaxY, cellMaxZ,
								      &bestDist, &bestPoly ) ){
									hitThisCell = 1;
								}
							}
						}
					}
				}
			}

			if( hitThisCell ){
				break;
			}

			curX = line[0].vx + line[2].vx * stepT;
			curY = line[0].vy + line[2].vy * stepT;
			curZ = line[0].vz + line[2].vz * stepT;

			if( invDirX > 0.0f ){
				tMaxX = ( cellMaxX - curX ) * invDirX;
				if( lastAxis == 0 && tMaxX < COL_DDA_EPSILON ){
					tMaxX = FLOAT_MAX;
				}
				nextX = cellX + 1;
			} else if( invDirX < 0.0f ){
				tMaxX = ( cellMinX - curX ) * invDirX;
				if( lastAxis == 0 && tMaxX < COL_DDA_EPSILON ){
					tMaxX = FLOAT_MAX;
				}
				nextX = cellX - 1;
			} else {
				tMaxX = FLOAT_MAX;
				nextX = cellX;
			}

			if( invDirY > 0.0f ){
				tMaxY = ( cellMaxY - curY ) * invDirY;
				if( lastAxis == 1 && tMaxY < COL_DDA_EPSILON ){
					tMaxY = FLOAT_MAX;
				}
				nextY = cellY + 1;
			} else if( invDirY < 0.0f ){
				tMaxY = ( cellMinY - curY ) * invDirY;
				if( lastAxis == 1 && tMaxY < COL_DDA_EPSILON ){
					tMaxY = FLOAT_MAX;
				}
				nextY = cellY - 1;
			} else {
				tMaxY = FLOAT_MAX;
				nextY = cellY;
			}

			if( invDirZ > 0.0f ){
				tMaxZ = ( cellMaxZ - curZ ) * invDirZ;
				if( lastAxis == 2 && tMaxZ < COL_DDA_EPSILON ){
					tMaxZ = FLOAT_MAX;
				}
				nextZ = cellZ + 1;
			} else if( invDirZ < 0.0f ){
				tMaxZ = ( cellMinZ - curZ ) * invDirZ;
				if( lastAxis == 2 && tMaxZ < COL_DDA_EPSILON ){
					tMaxZ = FLOAT_MAX;
				}
				nextZ = cellZ - 1;
			} else {
				tMaxZ = FLOAT_MAX;
				nextZ = cellZ;
			}

			if( tMaxX < tMaxY ){
				winner = ( tMaxZ < tMaxX ) ? 2 : 0;
			} else {
				winner = ( tMaxZ < tMaxY ) ? COL_DDA_STEP_Z_ALT : 1;
			}

			if( winner == 0 ){
				if( invDirX < 0.0f ){
					if( nextX < 0 ){
						break;
					}
					cellMaxX = cellMinX;
					stepT = ( cellMinX - line[0].vx ) * invDirX;
					cellMinX = col_raycast_div( (float)nextX * grid->extent[0], (float)nx ) + grid->bounds_min[0];
				} else {
					if( nx < nextX ){
						break;
					}
					cellMinX = cellMaxX;
					stepT = ( cellMaxX - line[0].vx ) * invDirX;
					cellMaxX = col_raycast_div( (float)( nextX + 1 ) * grid->extent[0], (float)nx ) + grid->bounds_min[0];
				}
				lastAxis = 0;
				cellX = nextX;
			} else if( winner == 1 ){
				if( invDirY < 0.0f ){
					if( nextY < 0 ){
						break;
					}
					cellMaxY = cellMinY;
					stepT = ( cellMinY - line[0].vy ) * invDirY;
					cellMinY = col_raycast_div( (float)nextY * grid->extent[1], (float)ny ) + grid->bounds_min[1];
				} else {
					if( ny < nextY ){
						break;
					}
					cellMinY = cellMaxY;
					stepT = ( cellMaxY - line[0].vy ) * invDirY;
					cellMaxY = col_raycast_div( (float)( nextY + 1 ) * grid->extent[1], (float)ny ) + grid->bounds_min[1];
				}
				lastAxis = 1;
				cellY = nextY;
			} else if( winner == 2 ){
				if( invDirZ < 0.0f ){
					if( nextZ < 0 ){
						break;
					}
					cellMaxZ = cellMinZ;
					stepT = ( cellMinZ - line[0].vz ) * invDirZ;
					cellMinZ = col_raycast_div( (float)nextZ * grid->extent[2], (float)nz ) + grid->bounds_min[2];
				} else {
					if( nz < nextZ ){
						break;
					}
					cellMinZ = cellMaxZ;
					stepT = ( cellMaxZ - line[0].vz ) * invDirZ;
					cellMaxZ = col_raycast_div( (float)( nextZ + 1 ) * grid->extent[2], (float)nz ) + grid->bounds_min[2];
				}
				lastAxis = 2;
				cellZ = nextZ;
			} else {

				if( invDirZ < 0.0f ){
					if( nextZ < 0 ){
						break;
					}
					cellMaxZ = cellMinZ;
					stepT = ( cellMinZ - line[0].vz ) * invDirZ;
					cellMinZ = col_raycast_div( (float)nextZ * grid->extent[0], (float)nx ) + grid->bounds_min[0];
				} else {
					if( nz < nextZ ){
						break;
					}
					cellMinZ = cellMaxZ;
					stepT = ( cellMaxZ - line[0].vz ) * invDirZ;
					cellMaxZ = col_raycast_div( (float)( nextZ + 1 ) * grid->extent[0], (float)nx ) + grid->bounds_min[0];
				}
				lastAxis = 2;
				cellZ = nextZ;
			}

			if( 1.0f < stepT ){
				break;
			}

			if( 0 <= cellX && 0 <= cellY && 0 <= cellZ && cellX < nx && cellY < ny && cellZ < nz ){
				cellData = HZD_GridCell( grid, cellX, cellY, cellZ );
			} else {
				cellData = NULL;
			}
		}
	}
}


COL_POLY *COL_LineCheckImpl( FVECTOR *line, FVECTOR *hitResult, u_int mask, u_int layerMask )
{
	FVECTOR		lineBBox[2];
	FVECTOR		localLine[3];
	float		lenSq;
	int		lastMode;
	int		n_movers;
	int		i;
	COL_MOVER	*mover;
	u_int		moverType;
	COL_HAZNODE	*node;
	COL_HAZNODE	*childPost;

	lenSq = line[2].vx * line[2].vx + line[2].vy * line[2].vy + line[2].vz * line[2].vz;
	if( lenSq < 0.5f || 0x1.1c3794p+53f < lenSq ){
		return 0;
	}

	COL_RayCheckFlag = 1;
	COL_HitDistance = FLOAT_MAX;
	COL_HitOctreeScratch = NULL;
	mask |= COL_MASK_RAYCAST_ONLY;
	COL_HitOwner = NULL;
	COL_HitPoly = NULL;
	col_MinVec( &lineBBox[0], &line[0], &line[1] );
	col_MaxVec( &lineBBox[1], &line[0], &line[1] );
	COL_HitResultOut = hitResult;
	COL_QueryLine = line;

	COL_TestLineVsGrid( line, mask, &lineBBox[ 0 ].vx, layerMask );
	COL_TestLineVsOctree( HZD_CurrentListNode, mask, &lineBBox[ 0 ].vx, layerMask );
	if( COL_HitPoly != NULL ){
		COL_HitPlaneVec = COL_HitPoly->normal;
	}

	lastMode = COL_MOVER_TYPE_IDENTITY;
	n_movers = HZD_CurrentTrapManager->instanceCount;

	for( i = n_movers - 1; i >= 0; i-- ){
		mover = HZD_CurrentTrapManager->index[ i ];
		if( mover->transformFlags & COL_MOVER_DISABLED ){
			continue;
		}

		moverType = mover->transformFlags & COL_MOVER_TYPE_MASK;
		node = NULL;

		if( moverType == COL_MOVER_TYPE_TRANSLATE ){
			lastMode = COL_MOVER_TYPE_TRANSLATE;
			localLine[0].vx = line[0].vx + mover->inverse.row[ 3 ].vx;
			localLine[0].vy = line[0].vy + mover->inverse.row[ 3 ].vy;
			localLine[0].vz = line[0].vz + mover->inverse.row[ 3 ].vz;
			localLine[1].vx = line[1].vx + mover->inverse.row[ 3 ].vx;
			localLine[1].vy = line[1].vy + mover->inverse.row[ 3 ].vy;
			localLine[1].vz = line[1].vz + mover->inverse.row[ 3 ].vz;
			localLine[2].vx = localLine[1].vx - localLine[0].vx;
			localLine[2].vy = localLine[1].vy - localLine[0].vy;
			localLine[2].vz = localLine[1].vz - localLine[0].vz;
			localLine[2].vw = localLine[1].vw - localLine[0].vw;
			col_MinVec( &lineBBox[0], &localLine[0], &localLine[1] );
			col_MaxVec( &lineBBox[1], &localLine[0], &localLine[1] );
			COL_QueryLine = localLine;
			node = mover->root;
		} else if( moverType < 3 ){
			if( moverType == COL_MOVER_TYPE_IDENTITY ){
				if( lastMode != COL_MOVER_TYPE_IDENTITY ){
					lastMode = COL_MOVER_TYPE_IDENTITY;
					col_MinVec( &lineBBox[0], &line[0], &line[1] );
					col_MaxVec( &lineBBox[1], &line[0], &line[1] );
					COL_QueryLine = line;
				}
				node = mover->root;
			}

		} else if( moverType == COL_MOVER_TYPE_MATRIX ){
			lastMode = COL_MOVER_TYPE_MATRIX;
			col_TransformMoverPoint( &localLine[0], &line[0], mover );
			col_TransformMoverPoint( &localLine[1], &line[1], mover );
			localLine[2].vx = localLine[1].vx - localLine[0].vx;
			localLine[2].vy = localLine[1].vy - localLine[0].vy;
			localLine[2].vz = localLine[1].vz - localLine[0].vz;
			localLine[2].vw = localLine[1].vw - localLine[0].vw;
			col_MinVec( &lineBBox[0], &localLine[0], &localLine[1] );
			col_MaxVec( &lineBBox[1], &localLine[0], &localLine[1] );
			COL_QueryLine = localLine;
			node = mover->root;
		}

		if( node == NULL ){
			continue;
		}

		if( node->child_b != NULL ){
			COL_TestLineVsAttachedNode( mover, node->child_b, &lineBBox[ 0 ].vx, mask, layerMask );
		}
		if( !( node->flags2 & COL_NODE_DISABLED ) ){
			if( node->bbox_min.vx <= lineBBox[1].vx && lineBBox[0].vx <= node->bbox_max.vx &&
			    node->bbox_min.vy <= lineBBox[1].vy && lineBBox[0].vy <= node->bbox_max.vy &&
			    node->bbox_min.vz <= lineBBox[1].vz && lineBBox[0].vz <= node->bbox_max.vz ){
				if( node->ptree == NULL ){
					childPost = node->child_a;
				} else {
					if( node->mask & mask ){
						continue;
					}
					COL_TestLineVsPolyList( mover, node, &lineBBox[ 0 ].vx, mask, layerMask );
					childPost = node->child_a;
				}
				if( childPost != NULL ){
					COL_TestLineVsAttachedNode( mover, childPost, &lineBBox[ 0 ].vx, mask, layerMask );
				}
			}
		}
	}

	if( COL_HitOwner != NULL ){
		moverType = COL_HitOwner->transformFlags & COL_MOVER_TYPE_MASK;
		if( moverType == COL_MOVER_TYPE_TRANSLATE ){
			COL_HitPlaneVec = COL_HitPoly->normal;
			if( COL_HitResultOut != NULL ){
				COL_HitResultOut->vx += COL_HitOwner->world.row[ 3 ].vx;
				COL_HitResultOut->vy += COL_HitOwner->world.row[ 3 ].vy;
				COL_HitResultOut->vz += COL_HitOwner->world.row[ 3 ].vz;
			}
		} else if( moverType < 3 ){
			if( moverType == COL_MOVER_TYPE_IDENTITY ){
				COL_HitPlaneVec = COL_HitPoly->normal;
			}
		} else if( moverType == COL_MOVER_TYPE_MATRIX ){
			col_InverseTransformNormal( &COL_HitPlaneVec, &COL_HitPoly->normal, COL_HitOwner );
			if( COL_HitResultOut != NULL ){
				col_InverseTransformPoint( COL_HitResultOut, COL_HitResultOut, COL_HitOwner );
			}
		}
	}

	return COL_HitPoly;
}

COL_POLY *COL_LineCheck( FVECTOR *line, FVECTOR *hitResult, u_int mask )
{
	return COL_LineCheckImpl( line, hitResult, mask, -1 );
}

COL_POLY *COL_LineCheckAlt( FVECTOR *line, FVECTOR *hitResult, u_int mask, u_int layerMask )
{
	return COL_LineCheckImpl( line, hitResult, mask, layerMask );
}

COL_POLY *COL_LineCheckPoly( FVECTOR *line, COL_POLY *poly, FVECTOR *hitResult, u_int mask )
{
	FVECTOR	hitPoint ;
	float	behind ;
	float	lenSq ;

	if( poly == NULL ) return NULL ;

	lenSq = line[ 2 ].vx * line[ 2 ].vx + line[ 2 ].vy * line[ 2 ].vy +
		line[ 2 ].vz * line[ 2 ].vz ;
	if( lenSq < 0.5f || 0x1.1c3794p+53f < lenSq ) return NULL ;
	if( poly->mask & ( mask | COL_MASK_RAYCAST_ONLY ) ) return NULL ;

	if( !col_TestPolyVU0( line, poly, &hitPoint, &behind ) ) return NULL ;
	if( hitResult != NULL ) *hitResult = hitPoint ;
	return poly ;
}

void COL_TestLineVsAttachedNode( COL_MOVER *owner, COL_HAZNODE *node, float *lineBBox, u_int mask, u_int layerMask )
{
	COL_HAZNODE	*childPost;

	if( node->child_b != NULL ){
		COL_TestLineVsAttachedNode( owner, node->child_b, lineBBox, mask, layerMask );
	}
	if( node->flags2 & COL_NODE_DISABLED ){
		return;
	}

	if( !( node->bbox_min.vx <= lineBBox[4] && lineBBox[0] <= node->bbox_max.vx &&
	       node->bbox_min.vy <= lineBBox[5] && lineBBox[1] <= node->bbox_max.vy &&
	       node->bbox_min.vz <= lineBBox[6] && lineBBox[2] <= node->bbox_max.vz ) ){
		return;
	}

	if( node->ptree == NULL ){
		childPost = node->child_a;
	} else {
		if( node->mask & mask ){
			return;
		}
		COL_TestLineVsPolyList( owner, node, lineBBox, mask, layerMask );
		childPost = node->child_a;
	}
	if( childPost != NULL ){
		COL_TestLineVsAttachedNode( owner, childPost, lineBBox, mask, layerMask );
	}
}
