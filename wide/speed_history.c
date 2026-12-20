#include "speed_history.h"
#include <string.h>

bool speed_history_update(speed_history_t *history,dashboard_state_t state,int64_t second)
{
    if (state.status==DISPLAY_NO_PHONE || state.status==DISPLAY_PAIRING) {
        bool changed=history->started;
        history->started=false;
        return changed;
    }
    bool advanced=!history->started || second!=history->second;
    if (!history->started || second<history->second || second-history->second>=HISTORY_SECONDS) {
        memset(history->speed,0xff,sizeof(history->speed));
    } else {
        for (int64_t t=history->second+1;t<=second;++t)
            history->speed[t%HISTORY_SECONDS]=HISTORY_MISSING;
    }
    history->started=true;
    history->second=second;
    unsigned index=second%HISTORY_SECONDS;
    uint16_t value=(state.status==DISPLAY_TRACKING && state.speed_valid) ? state.speed_kmh : HISTORY_MISSING;
    bool changed=advanced || history->speed[index]!=value;
    history->speed[index]=value;
    return changed;
}
