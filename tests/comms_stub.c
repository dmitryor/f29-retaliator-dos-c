// comms_stub.c: Stands in for f_comms.c in the menu test, which has no serial
// link. Choosing head to head leads straight back to the menu.
#include "f_comms.h"

#include "f_menu.h"

enum MenuStatus RunHeadToHeadMenu(void) {
  return kMenuOk;
}
