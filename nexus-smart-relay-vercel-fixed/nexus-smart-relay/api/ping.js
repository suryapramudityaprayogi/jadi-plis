// Endpoint diagnostik sederhana untuk memastikan Vercel membangun folder /api.
export function GET() {
  return new Response(JSON.stringify({ ok: true, message: "Vercel API aktif" }), {
    status: 200,
    headers: {
      "Content-Type": "application/json; charset=utf-8",
      "Cache-Control": "no-store, max-age=0"
    }
  });
}
