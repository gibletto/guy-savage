#include "mgs_type.h"
#include "gcl_runtime.h"
#include "libgv.h"
#include "libgcl.h"

enum {
	OP_END,
	OP_MNS, OP_NOT, OP_NEG,
	OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD,
	OP_LSL, OP_LSR,
	OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE,
	OP_OR, OP_AND, OP_XOR,
	OP_OROR, OP_ANDAND,
	OP_SET,
	OP_COMMA
} ;

u_int GCL_EvalOp( int op, u_int value1, u_int value2 )
{
	switch( op ){
	case OP_MNS:
		return 0U - value2;
	case OP_NOT:	return !value2;
	case OP_NEG:	return ~value2;
	case OP_ADD:	return value1 + value2;
	case OP_SUB:	return value1 - value2;
	case OP_MUL:	return value1 * value2;
	case OP_DIV:
		if( value2 == 0 ){
			DBG_Printf( "GCL : Zero division" );
		}
		return ( int )value1 / ( int )value2;
	case OP_MOD:
		return ( int )value1 % ( int )value2;
	case OP_LSL:	return value1 << value2;
	case OP_LSR:	return value1 >> value2;
	case OP_EQ:		return ( value1 == value2 );
	case OP_NE:		return ( value1 != value2 );
	case OP_LT:		return ( ( int )value1 < ( int )value2 );
	case OP_LE:		return ( ( int )value2 < ( int )value1 ) ^ 1;
	case OP_GT:		return ( ( int )value2 < ( int )value1 );
	case OP_GE:		return ( ( int )value1 < ( int )value2 ) ^ 1;
	case OP_OR:		return value1 | value2;
	case OP_AND:	return value1 & value2;
	case OP_XOR:	return value1 ^ value2;
	case OP_OROR:	return ( value1 != 0 ) || ( value2 != 0 );
	case OP_ANDAND:	return ( value1 != 0 ) && ( value2 != 0 );
	case OP_SET:	return value2;
	default:		return 0;
	}
}

typedef struct {
	int value;
	char *ptr;
} EXPR_STACK;

#define MAX_STACK	8

int GCL_EvalExpr( u_char *data )
{
	u_int type;
	u_char *p;
	EXPR_STACK *sp;
	EXPR_STACK expr_stack[ MAX_STACK ];

	sp = expr_stack;
	p = data;

	for( ;; ){
		type = *p;

		if( ( type & GCL_OP_MASK ) == GCL_OP ){
			int op;

			op = type & ~GCL_OP_MASK;
			sp --;
			if( op == OP_END ){
				return sp[ 0 ].value;
			} else if( op == OP_SET ){
				GCL_ASSERT( sp[ -1 ].ptr != NULL );
				if( GCL_TAG( GCL_GetByte( sp[ -1 ].ptr ) ) == GCL_LOCAL ){
					int no;
					no = GCL_GetByte( sp[ -1 ].ptr ) & 0x0F;
					GCL_SetLocalArgs( no, sp[ 0 ].value );
				} else {
					GCL_SetVar( ( u_char * )sp[ -1 ].ptr, sp[ 0 ].value );
				}
				sp[ -1 ].value = sp[ 0 ].value;
			} else {
				sp[ -1 ].value = GCL_EvalOp( op, sp[ -1 ].value, sp[ 0 ].value );
				sp[ -1 ].ptr = NULL;
			}
			p ++;
		} else {
			GCL_WORD val;

			sp->ptr = ( char * )p;
			p = GCL_GetNextValue( p, &type, &val );
			if( type == GCL_BLOCK ){
				GCL_ExecBlockBody( ( u_char * )val, NULL, 0 );
				sp->value = GCL_Status;
			} else {
				sp->value = ( int )val;
			}
			sp++;
		}
	}
}
