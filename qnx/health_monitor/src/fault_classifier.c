/* (service, status) -> fault code (A-14, spec 5.3, 6.5). Pure. */
#include "health_monitor.h"

fault_code_t classify_fault(service_id_t service, service_status_t status)
{
    if (status != SVC_LOST) {
        return F_NONE;
    }
    switch (service) {
    case SVC_INGRESS: return F_INGRESS_LOST;
    case SVC_CORE:    return F_CORE_LOST;
    case SVC_GUARD:   return F_GUARD_LOST;
    case SVC_HEALTH:  return F_HEALTH_MONITOR_LOST;
    case SVC_LOGGER:  return F_LOGGER_LOST;
    default:          return F_NONE;
    }
}
