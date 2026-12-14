/* Policy config (spec 8). Pure except config_load(), which reads a file. */
#ifndef SENTINEL_CONFIG_H
#define SENTINEL_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SENTINEL_DEFAULT_CONFIG "/tmp/sentinel/safety_policy.json"

typedef struct {
    int32_t max_speed_mm_s, max_accel_mm_s2, max_decel_mm_s2, max_angular_mrad_s;
    int32_t max_sensor_age_ms, max_proposal_age_ms, max_authorization_lease_ms;
    int32_t planner_timeout_ms, reaction_budget_ms, stopping_margin_mm, hard_min_clearance_mm;
} core_policy_t;

typedef struct {
    int32_t max_speed_mm_s, max_angular_mrad_s, max_lease_ms, control_tick_ms;
    bool fast_stop_on_core_disconnect;
} guard_policy_t;

typedef struct {
    int32_t heartbeat_period_ms, heartbeat_timeout_ms;
} health_policy_t;

typedef struct {
    char listen_addr[64];
    int32_t listen_port, network_max_frame_bytes, max_connections;
} ingress_policy_t;

typedef struct {
    core_policy_t core;
    guard_policy_t guard;
    health_policy_t health;
    ingress_policy_t ingress;
} sentinel_config_t;

/* False with a reason in err if anything is missing, unknown, duplicated or out of bounds. */
bool config_parse(const char *json, size_t len, sentinel_config_t *cfg, char *err, size_t errlen);
bool config_load(const char *path, sentinel_config_t *cfg, char *err, size_t errlen);

#endif
