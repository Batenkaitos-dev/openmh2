#ifndef PAL_NET_H
#define PAL_NET_H
/*
 * Net play (a development switch: mh2's --net-play): the online mode with mh2 at the other end of its lines. Pal_NetPlay is 1 when it is
 * on. Pal_NetPlaySettings answers in the place of the PS2's network settings (1: connected), Pal_NetPlayPortal in the place of the
 * provider's pages in the browser (BROWSER_*). Game code asks them only inside PLATFORM_PC blocks. A release build has none of it: there
 * Pal_NetPlay is the number 0. The three Pal_NetDrop calls look at what has come from another machine before the game takes it, and say 1
 * when it is not to be taken; in a release they are 0 too. Pal_NetAsked hears what the game asks the host, so that an answer can be held against
 * its question; Pal_NetHoldGoal, Pal_NetHunter and Pal_NetGoalEm keep a monster's goal inside what its kind means where the game itself changes the kind
 * and the number stays; Pal_NetMyCard puts the own hunter's card right before it leaves; Pal_NetFits and Pal_NetText are the second lock in the lobby message's readers. They stand here and not in pal.h because every call declared there gets a stub
 * in a build that does not define it (tools/pc/gen_stubs.py), a release's core too.
 */
#include "common.h"

#if PLATFORM_PC
/* The places where the game itself has to bear another's word. Pal_NetMend says 1 in net play; the harness can switch
 * each one off alone (--net-fuzz off@N: the control that it is needed), and Pal_NetMendOff says 1 then. */
enum NetMend {
    NET_MEND_SIDE = 1,                 /* the arena cup's teams with a player who has no side (in a release too) */
    NET_MEND_BESIDE,                   /* a place beside a hunter in an area that has no points */
    NET_MEND_LIST,                     /* a goal out of a list the monster's kind has not */
    NET_MEND_ROUTES,                   /* a route for a kind without routes */
    NET_MEND_ROUTE_END,                /* a route's point past that route's own end, a route of another area */
    NET_MEND_KIND_BITS,                /* a goal's kind of sixteen bits */
    NET_MEND_CAMERA,                   /* a camera script whose file is not loaded */
    NET_MEND_OLD_NUMBER,               /* a goal that became a hunter while its number is still the last goal's; nobody */
    NET_MEND_QUEST_LOOK,               /* a quest's number is looked up in the lists' own bounds, not by the game's lookup, which trusts it */
    NET_MEND_GOAL_EM,                  /* a goal that is a monster whose number no hunter has */
    NET_MEND_AMMO,                     /* a kind of ammunition there is not */
    NET_MEND_SETUP,                    /* the word before the quest: a ready-made hunter, a quest there is not */
    NET_MEND_GOAL_AREA,                /* a goal that is an area the map has not */
    NET_MEND_NEXT_AREA,                /* a monster in an area from which its kind goes nowhere */
    NET_MEND_SMALL,                    /* a word about a small monster or a townsman, whom every game runs for itself */
    NET_MEND_MARK,                     /* the quest's end or its goal met, where no quest runs or its script has no such mark */
    NET_MEND_PACK_AREA,                /* a monster in an area that a map of the pack's has not */
    NET_MEND_STEP,                     /* a step of the quest that neither its script nor its targets lead to */
    NET_MEND_GEAR,                     /* a card's gear: a piece's kind and level, a number one past a table's end */
    NET_MEND_WORD13                    /* no mend, for the control alone: what a class 13 hunter's console says of him beside his state is not heard */
};
/* Hunting with friends from the village (mh2's --net-play friends). The counter's pages, the gate, and the way to the hunt and home. */
enum { FRIENDS_DESK_STAY, FRIENDS_DESK_ENTRIES, FRIENDS_DESK_DROP, FRIENDS_DESK_TERMS, FRIENDS_DESK_CLOSE };    /* Pal_FriendsDeskStep: what the counter does next */
#define QUEST_DESK_FRIENDS 6           /* the counter's line, past Dos's five and the pack's one: never in QuestDesk.entries */
#define QUEST_DESK_STEP_FRIENDS 0x40   /* QuestDesk.step: the friends' pages */
#define TOWN_MODE_FRIENDS 0x51         /* gTownMode: the gate's question */
#define Pal_FriendsDesk() 0
#define Pal_FriendsLine() 0
#define Pal_FriendsDeskStart() 0
#define Pal_FriendsDeskStep(pad) FRIENDS_DESK_CLOSE
#define Pal_FriendsPosted() 0
#define Pal_FriendsTaken(id) ((void)0)
#define Pal_FriendsDropped() ((void)0)
#define Pal_FriendsGate() 0
#define Pal_FriendsGateStep(pad) ((void)0)
#define Pal_FriendsTick() ((void)0)
#define Pal_FriendsDraw() ((void)0)
#define Pal_FriendsDrawn() ((void)0)
#define Pal_FriendsMenu() ((void)0)
#define Pal_FriendsSetOut() 0
#define Pal_FriendsHunt() 0
#define Pal_FriendsNoHunt() ((void)0)
#define Pal_FriendsHuntOver() ((void)0)
#define Pal_FriendsCounts() 1
#define Pal_FriendsHealth(hp) (hp)
#define Pal_FriendsSupply(count) (count)
#define Pal_FriendsHere() 0
#define Pal_FriendsMotions(set) ((void)0)
#define Pal_FriendsMotionsFree() ((void)0)
#define Pal_FriendsMotionIs(id) 0
#define Pal_FriendsStand() ((void)0)
#define Pal_FriendsTownSay(to, cmd, data, n) ((void)0)
#define Pal_FriendsChat(text) ((void)0)
#define Pal_NetPlay() 0
#define Pal_NetPlayComing() 0
#define Pal_NetPlaySettings() 0
#define Pal_NetPlayPortal() 0
#define Pal_NetDropPacket(from, flags, data, len) 0
#define Pal_NetDropQuestMsg(from, msg) 0
#define Pal_NetDropLobbyMsg() 0
#define Pal_NetAsked(pkt) ((void)0)
#define Pal_NetMyCard(card) ((void)0)
#define Pal_NetMend(mend) 0
#define Pal_NetMendOff(mend) 0
#define Pal_NetHoldGoal(em) ((void)0)
#define Pal_NetHunter(em) 0
#define Pal_NetGoalEm(em) 0
#define Pal_NetFits(src, n) (n)
#endif

#endif
