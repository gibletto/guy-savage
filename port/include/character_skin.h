#pragma once

#ifdef __cplusplus
extern "C" {
#endif
int GS_CharacterSkinActive( void );
void GS_CharacterSkinSetWeapons( unsigned int first, unsigned int second );
int GS_CharacterSkinReplacesWeapon( unsigned int resource );
/* Both weapon ids as one word, so a reader cannot see a half-applied pair
   and so a cache can tell when the level changed them. */
unsigned long long GS_CharacterSkinWeaponPair( void );
#ifdef __cplusplus
}
#endif
