export async function fetchMeta() {
  const res = await fetch('/api/meta');
  if (!res.ok) throw new Error('Failed to load site metadata');
  return res.json();
}

export async function fetchDaily() {
  const res = await fetch('/api/daily');
  if (!res.ok) throw new Error('Failed to load daily schedule');
  return res.json();
}

export async function fetchAnime(params = {}) {
  const sp = new URLSearchParams();
  Object.entries(params).forEach(([k, v]) => {
    if (v !== undefined && v !== null && v !== '' && v !== 'all') {
      sp.set(k, String(v));
    }
  });
  const qs = sp.toString();
  const res = await fetch(`/api/anime${qs ? `?${qs}` : ''}`);
  if (!res.ok) throw new Error('Failed to load anime catalog');
  return res.json();
}

export async function createAnime(payload, apiKey) {
  const res = await fetch('/api/admin/anime', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'X-API-Key': apiKey,
    },
    body: JSON.stringify(payload),
  });
  const data = await res.json();
  if (!res.ok) throw new Error(data.error || 'Failed to add anime');
  return data;
}

export async function deleteAnime(id, apiKey) {
  const res = await fetch(`/api/admin/anime/${encodeURIComponent(id)}`, {
    method: 'DELETE',
    headers: {
      'X-API-Key': apiKey,
    },
  });
  const data = await res.json();
  if (!res.ok) throw new Error(data.error || 'Failed to delete anime');
  return data;
}

export async function askSystemAI(prompt) {
  const res = await fetch('/api/ai/ask', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ prompt }),
  });
  const data = await res.json();
  if (!res.ok) throw new Error(data.error || 'System AI request failed');
  return data;
}
