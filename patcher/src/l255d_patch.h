#ifndef XPM64_PATCH_H
#define XPM64_PATCH_H

#include "interface.h"

#define XPM64_USERINFO_ENTRIES 256

int xpm64_apply_all(CreateInterfaceFn engineFactory);
void xpm64_remove_all(void);
void xpm64_set_interfaces(CreateInterfaceFn engineFactory, CreateInterfaceFn gameFactory);
struct edict_t;
void xpm64_level_start(edict_t *list);
void xpm64_game_frame(void);

#endif  // XPM64_PATCH_H
