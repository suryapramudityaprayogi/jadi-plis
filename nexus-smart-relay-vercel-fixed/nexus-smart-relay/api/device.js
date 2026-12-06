import {
  addEvent,
  json,
  parseBody,
  publicState,
  readState,
  safeEquals,
  writeState,
} from "../lib/store.js";

function authorized(request) {
  const expected = process.env.DEVICE_TOKEN;
  const supplied = request.headers.get("x-device-token") || "";
  return Boolean(expected && safeEquals(supplied, expected));
}

export async function GET(request) {
  try {
    if (!authorized(request)) return json({ ok: false, error: "Token perangkat tidak valid." }, 401);
    const state = await readState();
    return json({ ok: true, state: publicState(state) });
  } catch (error) {
    return json({ ok: false, error: error.message || "Gagal membaca perintah" }, 500);
  }
}

export async function POST(request) {
  try {
    if (!authorized(request)) return json({ ok: false, error: "Token perangkat tidak valid." }, 401);
    const body = await parseBody(request);
    if (!body || !Array.isArray(body.actual)) {
      return json({ ok: false, error: "Data status aktual perangkat tidak valid." }, 400);
    }

    const state = await readState();
    const now = new Date().toISOString();

    for (const channel of state.channels) {
      const value = body.actual[channel.hw];
      if (typeof value === "boolean") channel.actual = value;
    }

    let physicalChanged = false;
    if (Array.isArray(body.physicalChanges)) {
      for (const change of body.physicalChanges) {
        if (!change || !Number.isInteger(change.hw) || typeof change.on !== "boolean") continue;
        const channel = state.channels.find((item) => item.hw === change.hw);
        if (!channel) continue;
        channel.desired = change.on;
        channel.actual = change.on;
        channel.updatedAt = now;
        physicalChanged = true;
        addEvent(state, `${channel.name} diubah melalui tombol fisik menjadi ${change.on ? "ON" : "OFF"}`, "physical");
      }
    }

    if (physicalChanged) state.revision += 1;
    state.device = { lastSeen: now };
    await writeState(state);
    return json({ ok: true, state: publicState(state) });
  } catch (error) {
    return json({ ok: false, error: error.message || "Gagal memperbarui status perangkat" }, 500);
  }
}
