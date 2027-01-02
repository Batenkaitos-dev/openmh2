#ifndef CONTENT_MAP_H
#define CONTENT_MAP_H

/*
 * The stage maps of a content pack (the content core).
 *
 * The game's tables by stage map hold the maps 0 to 25 (MAP_COUNT, area.h) in the PS2's layout, each with a size of its own (26, 28, 32, 36, 40, 52, 80), and
 * cannot grow. A map of the pack (an id from CONTENT_MAP_DOS on, for the client's hunting maps) keeps its row in the platform layer, found by the map id: the pack's
 * maps.tbl registers rows by id and nothing is sized to the highest. A site that indexes a table by a stage map reads it through MAP_AT, or asks the accessors
 * below: the row the platform layer holds when the pack registered that id, else the element of the game's table, the expression it always was.
 *
 * Off the content core MAP_AT is the index expression itself and MAP_LIKE is the map, so the PS2's build and the PC core without content are as they were.
 */




































































































#define MAP_AT(tab, arr, map) ((arr)[map])
#define MAP_LIKE(map) (map)
#define MAP_UI(map, what, dos) (dos)
#define CAMP_AREA() (gScene.campArea)
#define AREA_OR(tab, arr, id, none) ((arr)[id])
#define AREA_AT3(tab, arr, id, k) ((arr)[(id) * 3 + (k)])


#endif
