#ifndef __STG_CIPHER_H__
#define __STG_CIPHER_H__

#include "mgs_type.h"

#ifdef __cplusplus
extern "C" {
#endif

extern u_int STG_CipherKey ;
extern u_int STG_CipherStep ;

void STG_CipherSeed( u_short *key ) ;
void STG_CipherXor( void *buf, int size ) ;

#ifdef __cplusplus
}
#endif

#endif
