import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";

const backend = "http://127.0.0.1:8000";

export default defineConfig({
  plugins: [react()],
  server: {
    proxy: {
      "/ws": { target: backend, ws: true },
      "/meta": backend,
      "/scenario": backend,
      "/planner": backend,
      "/reset": backend,
      "/metrics": backend,
    },
  },
});
