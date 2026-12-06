import {
  addEvent,
  json,
  parseBody,
  publicState,
  readState,
  safeEquals,
  writeState,
} from "../lib/store.js";

export async function GET(request) {
  try {
    const expectedKey = process.env.DASHBOARD_KEY;
    const suppliedKey = request.headers.get("x-dashboard-key") || "";
    if (!expectedKey || !safeEquals(suppliedKey, expectedKey)) {
      return json({ ok: false, error: "Kunci dashboard salah atau belum dikonfigurasi." }, 401);
    }
    const state = await readState();
    return json({ ok: true, state: publicState(state) });
  } catch (error) {
    return json({ ok: false, error: error.message || "Gagal membaca status" }, 500);
  }
}

export async function POST(request) {
  try {
    const expectedKey = process.env.DASHBOARD_KEY;
    const suppliedKey = request.headers.get("x-dashboard-key") || "";
    if (!expectedKey || !safeEquals(suppliedKey, expectedKey)) {
      return json({ ok: false, error: "Kunci dashboard salah atau belum dikonfigurasi." }, 401);
    }

    const body = await parseBody(request);
    if (!body || typeof body.action !== "string") {
      return json({ ok: false, error: "Format permintaan tidak valid." }, 400);
    }

    const action = body.action;
    if (action === "auth") return json({ ok: true });

    const state = await readState();
    const now = new Date().toISOString();

    if (action === "add") {
      const used = new Set(state.channels.map((channel) => channel.hw));
      const hw = [0, 1, 2, 3].find((slot) => !used.has(slot));
      if (hw === undefined) {
        return json({ ok: false, error: "Maksimal 4 channel sesuai pin hardware yang terpasang." }, 409);
      }
      const channel = {
        id: `relay-${hw + 1}`,
        hw,
        name: `Relay ${hw + 1}`,
        desired: false,
        actual: false,
        updatedAt: now,
      };
      state.channels.push(channel);
      state.channels.sort((a, b) => a.hw - b.hw);
      state.revision += 1;
      addEvent(state, `${channel.name} ditambahkan dari dashboard`, "add");
    } else if (action === "remove") {
      const index = state.channels.findIndex((channel) => channel.id === body.id);
      if (index < 0) return json({ ok: false, error: "Channel tidak ditemukan." }, 404);
      const [removed] = state.channels.splice(index, 1);
      state.revision += 1;
      addEvent(state, `${removed.name} dihapus dari dashboard`, "remove");
    } else if (action === "set" || action === "toggle") {
      const channel = state.channels.find((item) => item.id === body.id);
      if (!channel) return json({ ok: false, error: "Channel tidak ditemukan." }, 404);
      const nextValue = action === "toggle" ? !channel.desired : body.on;
      if (typeof nextValue !== "boolean") {
        return json({ ok: false, error: "Nilai ON/OFF harus berupa boolean." }, 400);
      }
      channel.desired = nextValue;
      channel.updatedAt = now;
      state.revision += 1;
      addEvent(state, `${channel.name} diperintahkan ${nextValue ? "ON" : "OFF"} dari website`, "control");
    } else if (action === "rename") {
      const channel = state.channels.find((item) => item.id === body.id);
      const name = typeof body.name === "string" ? body.name.trim().slice(0, 28) : "";
      if (!channel) return json({ ok: false, error: "Channel tidak ditemukan." }, 404);
      if (!name) return json({ ok: false, error: "Nama channel tidak boleh kosong." }, 400);
      channel.name = name;
      channel.updatedAt = now;
      state.revision += 1;
      addEvent(state, `${channel.id} diganti nama menjadi ${name}`, "edit");
    } else {
      return json({ ok: false, error: "Aksi tidak dikenal." }, 400);
    }

    await writeState(state);
    return json({ ok: true, state: publicState(state) });
  } catch (error) {
    return json({ ok: false, error: error.message || "Gagal memperbarui status" }, 500);
  }
}
