#include "John_actions_table.h"
#include "John_damage_reactions.h"
#include "John_movement.h"
#include "John_combat.h"
#include "John_effects.h"
#include "John_hit_reactions.h"
#include "John_grab_cross.h"

/*
 * John's action table.  An action is one concrete move: MGS00_CharacterSetAction
 * (or MGS00_StateMachineRequest, which carries a state and an action together)
 * selects a row, the runtime calls enter once, act every frame, exit once.
 *
 * This is a different index space from John's *state* table in John_states.c --
 * "action 14" (knockdown) and "state 14" (guard) are unrelated numbers.
 *
 * Rows whose callback still carries its index are ones no evidence has named yet;
 * the comment says which domain they belong to and nothing more.  Rows whose
 * callback has a word in it were named from the developers' own debug text, from
 * a call site that spells the move out, or from the recorded runtime traces in
 * guy-savage-decomp/port/SHORTCUT-AUDIT.md.
 *
 * Deliberate quirks of the original table, kept as-is: rows 0/1/37 share one Act
 * with different blend/flags, row 27 repeats row 26 verbatim (there is no
 * MGS00_JohnAction27Act anywhere), and rows 7-13 share one enter/exit pair.
 */

#define JOHN_ACTION_NONE	0
#define JOHN_ACTION_DATA_NONE	{ .motionBlend = 0.0F }
#define JOHN_ACTION_DATA_80	{ .motionBlend = 80.0F }
#define JOHN_ACTION_DATA_10	{ .motionBlend = 10.0F }

MGS00_ACTION_ENTRY MGS00_JohnActions[ MGS00_JOHN_ACTION_COUNT ] = {
	/* 00  idle, slow blend in */
	{ MGS00_JohnAction00Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, 0, JOHN_ACTION_DATA_80 },
	/* 01  idle, snappy blend in (same Act as row 0) */
	{ MGS00_JohnAction00Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, 0, JOHN_ACTION_DATA_10 },
	/* 02  empty slot -- the Act body does nothing */
	{ MGS00_JohnUnusedAction02Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, 0, JOHN_ACTION_DATA_NONE },
	/* 03  recovery-family action, own exit (unnamed) */
	{ MGS00_JohnAction03Act, JOHN_ACTION_NONE,
		MGS00_JohnAction03Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 04  locomotion, exit stops motion speed (unnamed) */
	{ MGS00_JohnAction04Act, JOHN_ACTION_NONE,
		MGS00_JohnAction04Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 05  consumes the link reaction chosen by think-state 4 (unnamed) */
	{ MGS00_JohnAction05Act, JOHN_ACTION_NONE,
		MGS00_JohnAction05Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 06  locomotion, shares its stop-exit with row 36 (unnamed) */
	{ MGS00_JohnAction06Act, JOHN_ACTION_NONE,
		MGS00_JohnAction06Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 07  ordinary hit reaction; also routes to 35 or to the low-health path */
	{ MGS00_JohnHitReactionAct,
		MGS00_JohnHitReactionEnter,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 08  lethal-hit reaction, motion 41 -> 42/43 */
	{ MGS00_JohnLethalHitAct,
		MGS00_JohnHitReactionEnter,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 09  hit reaction with its own enter (unnamed) */
	{ MGS00_JohnAction09Act,
		MGS00_JohnAction09Enter,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 10  held by the player, until thrown or released */
	{ MGS00_JohnGrabbedByPlayerAct,
		MGS00_JohnAction09Enter,
		MGS00_JohnGrabbedByPlayerExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 11  hit reaction (unnamed) */
	{ MGS00_JohnAction11Act, JOHN_ACTION_NONE,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 12  damage shatter */
	{ MGS00_JohnShatterAct, JOHN_ACTION_NONE,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 13  damage shatter, second variant */
	{ MGS00_JohnShatterAltAct, JOHN_ACTION_NONE,
		MGS00_JohnHitReactionExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 14  knocked down and back up; the survivable end of the low-health branch */
	{ MGS00_JohnKnockdownAct,
		MGS00_JohnKnockdownEnter,
		MGS00_JohnKnockdownExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 15  death; requested with think-state 7 when health is exhausted */
	{ MGS00_JohnDeathAct, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 16  hit reaction (unnamed) */
	{ MGS00_JohnAction16Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 17  reappear off-screen while berserk; also John's spawn action */
	{ MGS00_JohnBerserkAppearAct, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 18  knockdown variant whose exit clears the sword-blade fade (unnamed) */
	{ MGS00_JohnAction18Act, JOHN_ACTION_NONE,
		MGS00_JohnAction18Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 19  same family as row 18, shares its exit (unnamed) */
	{ MGS00_JohnAction19Act, JOHN_ACTION_NONE,
		MGS00_JohnAction18Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 20  locomotion used by the steering think-states 12 and 13 (unnamed) */
	{ MGS00_JohnAction20Act, JOHN_ACTION_NONE,
		MGS00_JohnAction20Exit, 0,
		JOHN_ACTION_DATA_NONE },
	/* 21  combat move (unnamed) */
	{ MGS00_JohnAction21Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 22  drag along the link direction, part of the grab sequence (unnamed) */
	{ MGS00_JohnAction22Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 23  cross-grab start, ordinary target */
	{ MGS00_JohnCrossGrabAct,
		MGS00_JohnCrossGrabEnter,
		MGS00_JohnCrossGrabExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 24  cross-grab start, target flagged attackAttributes 0x10000 ("drill") */
	{ MGS00_JohnCrossGrabDrillAct,
		MGS00_JohnCrossGrabEnter,
		MGS00_JohnCrossGrabExit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 25  combat move (unnamed) */
	{ MGS00_JohnAction25Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 26  cross-grab variant (unnamed) */
	{ MGS00_JohnAction26Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 27  verbatim duplicate of row 26 in the original table; no Act of its own */
	{ MGS00_JohnAction26Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 28  locomotion variant (unnamed) */
	{ MGS00_JohnAction28Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 29  particle burst (unnamed) */
	{ MGS00_JohnAction29Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 30  particle burst variant (unnamed) */
	{ MGS00_JohnAction30Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 31  particle burst variant (unnamed) */
	{ MGS00_JohnAction31Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 32  scripted attack: face the player, then open a timed attack volume */
	{ MGS00_JohnAction32Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 33  empty slot -- the Act body does nothing */
	{ MGS00_JohnUnusedAction33Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 34  empty slot -- the Act body does nothing */
	{ MGS00_JohnUnusedAction34Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 35  dismemberment: the paired two-body finishing sequence */
	{ MGS00_JohnDismembermentAct, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, MGS00_ACTION_SPECIAL, JOHN_ACTION_DATA_NONE },
	/* 36  locomotion variant, reuses row 6's stop-exit (unnamed) */
	{ MGS00_JohnAction36Act, JOHN_ACTION_NONE,
		MGS00_JohnAction06Exit, MGS00_ACTION_SPECIAL,
		JOHN_ACTION_DATA_NONE },
	/* 37  idle again, no blend, flags 1 (same Act as rows 0 and 1) */
	{ MGS00_JohnAction00Act, JOHN_ACTION_NONE,
		JOHN_ACTION_NONE, 1, JOHN_ACTION_DATA_NONE }
} ;

#undef JOHN_ACTION_NONE
#undef JOHN_ACTION_DATA_NONE
#undef JOHN_ACTION_DATA_80
#undef JOHN_ACTION_DATA_10

/* The three table rows whose Act does nothing; kept so the indices stay put. */
void MGS00_JohnUnusedAction02Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	( void )john ;
	( void )time ;
}

void MGS00_JohnUnusedAction33Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	( void )john ;
	( void )time ;
}

void MGS00_JohnUnusedAction34Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	( void )john ;
	( void )time ;
}
