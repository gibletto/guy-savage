#ifndef __MGS00_JOHN_COMMANDS_H__
#define __MGS00_JOHN_COMMANDS_H__

#include "John.h"

/* A command entry pairs one of John's action indices with the attack-attribute
   bits that select it; MGS00_JohnCommands (John.c) is the default table. */

u_int MGS00_JohnCommandMask( MGS00_JOHN_COMMAND_ENTRY const *entry ) ;

int MGS00_JohnSelectCommand( MGS00_JOHN_COMMAND_ENTRY const *entry,
	u_int mask ) ;

void MGS00_JohnActionCommand( MGS00_JOHN *john ) ;

#endif
