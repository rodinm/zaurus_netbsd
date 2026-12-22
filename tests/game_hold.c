#include "../apps/pda/game_activity.h"
int main(void)
{
    int fd = game_hold();
    if (fd < 0) return 1;
    sleep(45);
    return 0;
}
