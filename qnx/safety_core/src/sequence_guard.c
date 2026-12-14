/* Session and sequence checks (A-07, spec 6.3). Pure. */
#include "safety_core.h"

uint16_t sequence_check(uint32_t current_session, uint32_t last_seq,
                        uint32_t session_id, uint32_t sequence_id)
{
    if (current_session == 0 || session_id != current_session) {
        return RC_SESSION_INVALID;
    }
    if (sequence_id == last_seq) {
        return RC_SEQ_DUPLICATE;
    }
    /* No wrap-around: after UINT32_MAX a new session is needed. */
    return sequence_id < last_seq ? RC_SEQ_OUT_OF_ORDER : RC_OK;
}
