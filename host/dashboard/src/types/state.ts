// Shape of the backend's /ws push. Server messages are passed through unchanged.
export interface Decision {
  sequence_id: number;
  decision: "APPROVE" | "REJECT";
  reason_code: string;
  requested_speed_mm_s: number;
  requested_angular_mrad_s: number;
  approved_speed_mm_s: number;
  approved_angular_mrad_s: number;
  authorization_id: number;
}

export interface Actuator {
  lease_state: string;
  authorization_id: number;
  applied_speed_mm_s: number;
  applied_angular_mrad_s: number;
  lease_remaining_ms: number;
  expiries_total: number;
}

export interface SystemStatus {
  safety_state: string;
  active_fault: string;
  services: Record<string, "OK" | "LATE" | "LOST">;
  events_dropped: number;
}

export interface SafetyEvent {
  event_id: number;
  event_type: string;
  source: string;
  severity: "INFO" | "WARNING" | "DEGRADED" | "CRITICAL";
  reason_code: string;
  state_before: string;
  state_after: string;
  fault_code?: string;
}

export interface Stats {
  n: number;
  median: number;
  p95: number;
  p99: number;
  max: number;
}

export type Obstacle =
  | { type: "box"; x: number; y: number; w: number; h: number }
  | { type: "circle"; x: number; y: number; r: number };

export interface BackendState {
  link: { server_kind: "qnx" | "mock" | null; server_build: string; age_ms: number | null };
  goal: { x: number; y: number };
  robot: { x: number; y: number; theta: number; v: number };
  obstacles: Obstacle[];
  sensor: {
    origin: [number, number];
    rays: [number, number][];
    frozen: boolean;
    valid: boolean;
    model_stopping_mm: number;
  };
  decision: Decision | null;
  reason_text: string | null;
  actuator: Actuator | null;
  system: SystemStatus | null;
  events: SafetyEvent[];
  metrics: {
    core_latency_ns: Stats | null;
    rtt_ms: Stats | null;
    expiry_detect_latency_ns: number | null;
    collisions: number;
  };
  planner: { running: boolean; mode: string; confidence_milli: number | null };
  scenario: {
    id: string | null;
    status: string;
    mock?: boolean;
    why?: string;
    failed?: string[];
  };
}
