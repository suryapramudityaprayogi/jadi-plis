const STATE_KEY = "smart-relay:v1:state";
const MAX_CHANNELS = 4;

export const HARDWARE = [
  { hw: 0, relayPin: 21, buttonPin: 13 },
  { hw: 1, relayPin: 22, buttonPin: 26 },
  { hw: 2, relayPin: 23, buttonPin: 14 },
  { hw: 3, relayPin: 25, buttonPin: 27 },
];

function makeDefaultState() {
  return {
    version: 1,
    revision: 1,
    channels: HARDWARE.map(({ hw }) => ({
      id: `relay-${hw + 1}`,
      hw,
      name: `Relay ${hw + 1}`,
      desired: false,
      actual: false,
      updatedAt: null,
    })),
    device: { lastSeen: null },
    events: [
      {
        id: `event-${Date.now()}`,
        at: new Date().toISOString(),
        message: "Sistem Smart Relay dibuat",
        kind: "system",
      },
    ],
  };
}

async function redisCommand(parts) {
  const url = process.env.UPSTASH_REDIS_REST_URL;
  const token = process.env.UPSTASH_REDIS_REST_TOKEN;
  if (!url || !token) {
    throw new Error("UPSTASH_REDIS_REST_URL dan UPSTASH_REDIS_REST_TOKEN belum diatur di Vercel.");
  }

  const response = await fetch(url, {
    method: "POST",
    headers: {
      Authorization: `Bearer ${token}`,
      "Content-Type": "application/json",
    },
    body: JSON.stringify(parts),
  });

  const payload = await response.json().catch(() => ({}));
  if (!response.ok || payload.error) {
    throw new Error(payload.error || `Upstash merespons HTTP ${response.status}`);
  }
  return payload.result;
}

export async function readState() {
  const stored = await redisCommand(["GET", STATE_KEY]);
  if (!stored) {
    const initial = makeDefaultState();
    await writeState(initial);
    return initial;
  }

  try {
    return typeof stored === "string" ? JSON.parse(stored) : stored;
  } catch {
    const initial = makeDefaultState();
    await writeState(initial);
    return initial;
  }
}

export async function writeState(state) {
  await redisCommand(["SET", STATE_KEY, JSON.stringify(state)]);
}

export function addEvent(state, message, kind = "info") {
  state.events = Array.isArray(state.events) ? state.events : [];
  state.events.unshift({
    id: `event-${Date.now()}-${Math.random().toString(36).slice(2, 7)}`,
    at: new Date().toISOString(),
    message,
    kind,
  });
  state.events = state.events.slice(0, 30);
}

export function publicState(state) {
  const lastSeenMs = state.device?.lastSeen ? Date.parse(state.device.lastSeen) : 0;
  return {
    ...state,
    device: {
      lastSeen: state.device?.lastSeen || null,
      online: Boolean(lastSeenMs && Date.now() - lastSeenMs < 45000),
    },
    hardware: HARDWARE,
    maxChannels: MAX_CHANNELS,
  };
}

export function json(data, status = 200) {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      "Content-Type": "application/json; charset=utf-8",
      "Cache-Control": "no-store, max-age=0",
    },
  });
}

export function safeEquals(a, b) {
  if (typeof a !== "string" || typeof b !== "string" || a.length !== b.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i += 1) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return diff === 0;
}

export async function parseBody(request) {
  try {
    return await request.json();
  } catch {
    return null;
  }
}
