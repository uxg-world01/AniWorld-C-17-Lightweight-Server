import React, { useState } from 'react';
import { IconClose } from './Icons.jsx';
import { createAnime } from '../api.js';

const DAYS = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'];

export default function AdminModal({ open, onClose, onCreated }) {
  const [apiKey, setApiKey] = useState('');
  const [submitting, setSubmitting] = useState(false);
  const [error, setError] = useState('');
  const [form, setForm] = useState({
    title: '',
    japaneseTitle: '',
    type: 'series',
    status: 'ongoing',
    episodes: 12,
    releasedEpisodes: 1,
    duration: '24 min',
    rating: 8.5,
    releaseDate: '2026-12-21',
    releaseDay: 'Saturday',
    releaseTime: '23:30 JST',
    updatedToday: true,
    hasSub: true,
    hasDub: true,
    subLanguages: 'English, Japanese, Hindi, Spanish',
    dubLanguages: 'English, Japanese',
    genres: 'Action, Dark Fantasy',
    studio: 'A-1 Pictures',
    season: 'Winter',
    year: 2026,
    rank: 'S',
    synopsis: '',
    image: '',
    banner: '',
  });

  if (!open) return null;

  const update = (k, v) => setForm((prev) => ({ ...prev, [k]: v }));

  const handleSubmit = async (e) => {
    e.preventDefault();
    setError('');
    if (!apiKey.trim()) {
      setError('Enter ADMIN_API_KEY from your .env file.');
      return;
    }
    if (!form.title.trim()) {
      setError('Title is required.');
      return;
    }

    const id = form.title
      .toLowerCase()
      .replace(/[^a-z0-9]+/g, '-')
      .replace(/^-|-$/g, '') + '-' + Math.floor(Math.random() * 900 + 100);

    const payload = {
      id,
      title: form.title.trim(),
      japaneseTitle: form.japaneseTitle.trim(),
      type: form.type,
      status: form.status,
      episodes: Number(form.episodes) || 0,
      releasedEpisodes: Number(form.releasedEpisodes) || 0,
      duration: form.duration.trim() || '24 min',
      rating: Number(form.rating) || 8.0,
      releaseDate: form.releaseDate.trim(),
      releaseDay: form.releaseDay,
      releaseTime: form.releaseTime.trim() || '23:00 JST',
      updatedToday: Boolean(form.updatedToday),
      hasSub: Boolean(form.hasSub),
      hasDub: Boolean(form.hasDub),
      subLanguages: form.subLanguages.split(',').map((s) => s.trim()).filter(Boolean),
      dubLanguages: form.hasDub ? form.dubLanguages.split(',').map((s) => s.trim()).filter(Boolean) : [],
      genres: form.genres.split(',').map((s) => s.trim()).filter(Boolean),
      studio: form.studio.trim() || 'TBA',
      season: form.season,
      year: Number(form.year) || 2026,
      rank: form.rank,
      synopsis: form.synopsis.trim() || 'Daily anime release added via AniWorld C++ Admin API.',
      image: form.image,
      banner: form.banner,
    };

    try {
      setSubmitting(true);
      await createAnime(payload, apiKey.trim());
      onCreated();
      onClose();
      setForm((prev) => ({ ...prev, title: '', japaneseTitle: '', synopsis: '' }));
    } catch (err) {
      setError(err.message);
    } finally {
      setSubmitting(false);
    }
  };

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="modal-window system-frame admin-window" onClick={(e) => e.stopPropagation()}>
        <button className="modal-close" onClick={onClose} aria-label="Close admin modal">
          <IconClose />
        </button>

        <div className="admin-header">
          <span className="system-tag">[ SYSTEM UPDATE ]</span>
          <h2>Publish Daily Anime Update</h2>
          <p className="muted">Secured by <code>ADMIN_API_KEY</code> in your server <code>.env</code> file.</p>
        </div>

        <form className="admin-form" onSubmit={handleSubmit}>
          {error && <div className="form-error">{error}</div>}

          <label className="field full">
            <span>Admin API Key (.env → ADMIN_API_KEY)</span>
            <input
              type="password"
              value={apiKey}
              onChange={(e) => setApiKey(e.target.value)}
              placeholder="Paste ADMIN_API_KEY from .env"
              autoComplete="off"
            />
          </label>

          <div className="form-grid">
            <label className="field">
              <span>Title *</span>
              <input value={form.title} onChange={(e) => update('title', e.target.value)} placeholder="e.g. Solo Leveling S3" />
            </label>
            <label className="field">
              <span>Japanese Title</span>
              <input value={form.japaneseTitle} onChange={(e) => update('japaneseTitle', e.target.value)} placeholder="Optional" />
            </label>

            <label className="field">
              <span>Format</span>
              <select value={form.type} onChange={(e) => update('type', e.target.value)}>
                <option value="series">Series</option>
                <option value="movie">Movie</option>
              </select>
            </label>
            <label className="field">
              <span>Status</span>
              <select value={form.status} onChange={(e) => update('status', e.target.value)}>
                <option value="ongoing">Ongoing</option>
                <option value="completed">Completed</option>
                <option value="upcoming">Upcoming</option>
              </select>
            </label>

            <label className="field">
              <span>Total Episodes</span>
              <input type="number" min="0" value={form.episodes} onChange={(e) => update('episodes', e.target.value)} />
            </label>
            <label className="field">
              <span>Released Episodes</span>
              <input type="number" min="0" value={form.releasedEpisodes} onChange={(e) => update('releasedEpisodes', e.target.value)} />
            </label>

            <label className="field">
              <span>Release Day</span>
              <select value={form.releaseDay} onChange={(e) => update('releaseDay', e.target.value)}>
                {DAYS.map((d) => <option key={d} value={d}>{d}</option>)}
              </select>
            </label>
            <label className="field">
              <span>Release Time</span>
              <input value={form.releaseTime} onChange={(e) => update('releaseTime', e.target.value)} placeholder="23:30 JST" />
            </label>

            <label className="field">
              <span>Rating (0–10)</span>
              <input type="number" step="0.1" min="0" max="10" value={form.rating} onChange={(e) => update('rating', e.target.value)} />
            </label>
            <label className="field">
              <span>Official Poster URL</span>
              <input value={form.image} onChange={(e) => update('image', e.target.value)} placeholder="https://s4.anilist.co/..." />
            </label>

            <label className="field">
              <span>Studio</span>
              <input value={form.studio} onChange={(e) => update('studio', e.target.value)} />
            </label>
            <label className="field">
              <span>Rank</span>
              <select value={form.rank} onChange={(e) => update('rank', e.target.value)}>
                <option value="S">S-Rank</option>
                <option value="A">A-Rank</option>
                <option value="B">B-Rank</option>
              </select>
            </label>
          </div>

          <div className="toggle-row">
            <label><input type="checkbox" checked={form.updatedToday} onChange={(e) => update('updatedToday', e.target.checked)} /> Updated Today</label>
            <label><input type="checkbox" checked={form.hasSub} onChange={(e) => update('hasSub', e.target.checked)} /> SUB Available</label>
            <label><input type="checkbox" checked={form.hasDub} onChange={(e) => update('hasDub', e.target.checked)} /> DUB Available</label>
          </div>

          <div className="form-grid">
            <label className="field">
              <span>Sub Languages (comma-separated)</span>
              <input value={form.subLanguages} onChange={(e) => update('subLanguages', e.target.value)} />
            </label>
            <label className="field">
              <span>Dub Languages (comma-separated)</span>
              <input value={form.dubLanguages} onChange={(e) => update('dubLanguages', e.target.value)} disabled={!form.hasDub} />
            </label>
          </div>

          <label className="field full">
            <span>Genres (comma-separated)</span>
            <input value={form.genres} onChange={(e) => update('genres', e.target.value)} />
          </label>

          <label className="field full">
            <span>Synopsis</span>
            <textarea rows="3" value={form.synopsis} onChange={(e) => update('synopsis', e.target.value)} placeholder="Short summary of the anime or movie..." />
          </label>

          <div className="modal-footer-actions">
            <button type="button" className="btn-secondary" onClick={onClose}>Cancel</button>
            <button type="submit" className="btn-primary" disabled={submitting}>
              {submitting ? 'Publishing...' : 'Publish Update'}
            </button>
          </div>
        </form>
      </div>
    </div>
  );
}
