import React, { useEffect, useState, useCallback } from 'react';
import { fetchMeta, fetchDaily, fetchAnime, deleteAnime } from './api.js';
import AnimeCard from './components/AnimeCard.jsx';
import AnimeModal from './components/AnimeModal.jsx';
import AdminModal from './components/AdminModal.jsx';
import SystemAI from './components/SystemAI.jsx';
import { IconSearch, IconPlus, IconBolt, IconGlobe } from './components/Icons.jsx';

const WEEKDAYS = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'];

export default function App() {
  const [meta, setMeta] = useState(null);
  const [daily, setDaily] = useState(null);
  const [items, setItems] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');

  const [status, setStatus] = useState('all');
  const [type, setType] = useState('all');
  const [audio, setAudio] = useState('all');
  const [lang, setLang] = useState('all');
  const [sort, setSort] = useState('latest');
  const [search, setSearch] = useState('');
  const [activeDay, setActiveDay] = useState('TODAY');

  const [selected, setSelected] = useState(null);
  const [adminOpen, setAdminOpen] = useState(false);

  const loadCore = useCallback(async () => {
    try {
      const [m, d] = await Promise.all([fetchMeta(), fetchDaily()]);
      setMeta(m);
      setDaily(d);
    } catch (err) {
      setError(err.message);
    }
  }, []);

  const loadCatalog = useCallback(async () => {
    try {
      setLoading(true);
      const res = await fetchAnime({
        status,
        type,
        audio,
        lang,
        sort,
        q: search.trim(),
      });
      setItems(res.items || []);
      setError('');
    } catch (err) {
      setError(err.message);
    } finally {
      setLoading(false);
    }
  }, [status, type, audio, lang, sort, search]);

  useEffect(() => {
    loadCore();
  }, [loadCore]);

  useEffect(() => {
    const t = setTimeout(loadCatalog, 150);
    return () => clearTimeout(t);
  }, [loadCatalog]);

  const handleCreated = () => {
    loadCore();
    loadCatalog();
  };

  const handleDelete = async (anime) => {
    const key = window.prompt('Enter ADMIN_API_KEY from .env to delete this entry:');
    if (!key) return;
    try {
      await deleteAnime(anime.id, key.trim());
      setSelected(null);
      loadCore();
      loadCatalog();
    } catch (err) {
      window.alert(err.message);
    }
  };

  const dailyList =
    activeDay === 'TODAY'
      ? daily?.updatedToday || []
      : daily?.schedule?.[activeDay] || [];

  const counts = meta?.counts || {};

  return (
    <div className="app-shell">
      {/* Ambient Shadow Monarch Aura Blobs */}
      <div className="aura-bg aura-violet" aria-hidden="true" />
      <div className="aura-bg aura-cyan" aria-hidden="true" />

      {/* Header */}
      <header className="navbar">
        <div className="container nav-inner">
          <a href="#top" className="brand">
            <span className="brand-mark">A</span>
            <div className="brand-text">
              <span className="brand-name">ANIWORLD</span>
              <span className="brand-sub">SHADOW MONARCH EDITION</span>
            </div>
          </a>

          <nav className="nav-links">
            <a href="#daily">Daily Updates</a>
            <a href="#catalog">Catalog</a>
            <a href="#aura">Transformation</a>
          </nav>

          <button className="btn-primary btn-sm" onClick={() => setAdminOpen(true)}>
            <IconPlus /> Daily Update
          </button>
        </div>
      </header>

      {/* Hero Section — Sung Jinwoo Full Transformation Aura */}
      <section id="top" className="hero">
        <img
          src="/images/hero-jinwoo-aura.jpg"
          alt="Sung Jinwoo Shadow Monarch Transformation Aura"
          className="hero-bg-img"
        />
        <div className="hero-overlay" />
        <div className="container hero-content">
          <div className="system-notice">
            <IconBolt /> [SYSTEM] DAILY ANIME DATABASE ONLINE · {meta?.today?.toUpperCase() || 'LIVE'}
          </div>
          <h1 className="hero-title">
            <span className="glow-text">ARISE</span> IN THE WORLD OF{' '}
            <span className="accent-gradient">ANIME</span>
          </h1>
          <p className="hero-subtitle">
            Track daily anime releases across <strong>ongoing</strong>, <strong>completed</strong>, and{' '}
            <strong>upcoming</strong> series &amp; movies. Instant <strong>SUB / DUB</strong> audio status
            and full language availability powered by an ultra-lightweight C++17 backend.
          </p>

          <div className="hero-actions">
            <a href="#catalog" className="btn-primary">Explore Catalog</a>
            <a href="#daily" className="btn-secondary">Today&apos;s Drops ({counts.updatedToday || 0})</a>
          </div>

          <div className="stat-strip">
            <div className="stat-box">
              <span className="stat-num">{counts.total || 0}</span>
              <span className="stat-label">Total Titles</span>
            </div>
            <div className="stat-box">
              <span className="stat-num cyan">{counts.ongoing || 0}</span>
              <span className="stat-label">Ongoing</span>
            </div>
            <div className="stat-box">
              <span className="stat-num violet">{counts.completed || 0}</span>
              <span className="stat-label">Completed</span>
            </div>
            <div className="stat-box">
              <span className="stat-num amber">{counts.upcoming || 0}</span>
              <span className="stat-label">Upcoming</span>
            </div>
            <div className="stat-box">
              <span className="stat-num">{counts.movies || 0}</span>
              <span className="stat-label">Movies</span>
            </div>
          </div>
        </div>
      </section>

      {/* Daily Updates Schedule */}
      <section id="daily" className="section container">
        <div className="section-head">
          <div>
            <span className="system-tag">[ DAILY QUEST · SCHEDULE ]</span>
            <h2>Daily Anime Updates</h2>
          </div>
          <div className="day-tabs">
            <button
              className={`day-tab ${activeDay === 'TODAY' ? 'active' : ''}`}
              onClick={() => setActiveDay('TODAY')}
            >
              <IconBolt /> Today ({daily?.updatedToday?.length || 0})
            </button>
            {WEEKDAYS.map((d) => (
              <button
                key={d}
                className={`day-tab ${activeDay === d ? 'active' : ''}`}
                onClick={() => setActiveDay(d)}
              >
                {d.slice(0, 3)}
              </button>
            ))}
          </div>
        </div>

        {dailyList.length === 0 ? (
          <div className="empty-box">No releases scheduled for {activeDay}.</div>
        ) : (
          <div className="daily-strip">
            {dailyList.map((a) => (
              <div
                key={`daily-${a.id}`}
                className="daily-card"
                onClick={() => setSelected(a)}
                role="button"
                tabIndex={0}
                onKeyDown={(e) => { if (e.key === 'Enter') setSelected(a); }}
              >
                <img
                  src={a.image}
                  alt={a.title}
                  className="daily-thumb"
                  loading="lazy"
                  referrerPolicy="no-referrer"
                />
                <div className="daily-info">
                  <div className="daily-top-row">
                    <span className="daily-time">{a.releaseTime}</span>
                    <span className={`mini-status ${a.status}`}>{a.status}</span>
                  </div>
                  <h4>{a.title}</h4>
                  <div className="daily-tags">
                    {a.hasSub && <span className="pill-sub">SUB</span>}
                    {a.hasDub && <span className="pill-dub">DUB</span>}
                    <span className="daily-ep">
                      {a.type === 'movie' ? a.duration : `EP ${a.releasedEpisodes}/${a.episodes || '?'}`}
                    </span>
                  </div>
                </div>
              </div>
            ))}
          </div>
        )}
      </section>

      {/* Full Filterable Catalog */}
      <section id="catalog" className="section container">
        <div className="section-head">
          <div>
            <span className="system-tag">[ HUNTER ARCHIVE · CATALOG ]</span>
            <h2>Series &amp; Movies Database</h2>
          </div>
          <div className="search-wrap">
            <IconSearch />
            <input
              type="text"
              value={search}
              onChange={(e) => setSearch(e.target.value)}
              placeholder="Search title, studio, genre..."
              aria-label="Search anime"
            />
          </div>
        </div>

        {/* Filter Bar */}
        <div className="filter-panel system-frame">
          <div className="filter-group">
            <span className="filter-label">Status</span>
            <div className="pill-row">
              {['all', 'ongoing', 'completed', 'upcoming'].map((s) => (
                <button
                  key={s}
                  className={`filter-pill ${status === s ? 'active' : ''}`}
                  onClick={() => setStatus(s)}
                >
                  {s}
                </button>
              ))}
            </div>
          </div>

          <div className="filter-group">
            <span className="filter-label">Format</span>
            <div className="pill-row">
              {['all', 'series', 'movie'].map((t) => (
                <button
                  key={t}
                  className={`filter-pill ${type === t ? 'active' : ''}`}
                  onClick={() => setType(t)}
                >
                  {t}
                </button>
              ))}
            </div>
          </div>

          <div className="filter-group">
            <span className="filter-label">Audio</span>
            <div className="pill-row">
              {[
                { key: 'all', label: 'All' },
                { key: 'sub', label: 'SUB' },
                { key: 'dub', label: 'DUB' },
                { key: 'both', label: 'SUB + DUB' },
              ].map((o) => (
                <button
                  key={o.key}
                  className={`filter-pill ${audio === o.key ? 'active' : ''}`}
                  onClick={() => setAudio(o.key)}
                >
                  {o.label}
                </button>
              ))}
            </div>
          </div>

          <div className="filter-selects">
            <label className="select-wrap">
              <IconGlobe />
              <select value={lang} onChange={(e) => setLang(e.target.value)} aria-label="Filter by language">
                <option value="all">All Languages</option>
                {(meta?.languages || []).map((l) => (
                  <option key={l} value={l}>{l}</option>
                ))}
              </select>
            </label>

            <label className="select-wrap">
              <select value={sort} onChange={(e) => setSort(e.target.value)} aria-label="Sort anime">
                <option value="latest">Latest Updates</option>
                <option value="rating">Highest Rated</option>
                <option value="title">A – Z Title</option>
              </select>
            </label>
          </div>
        </div>

        {error && <div className="form-error">{error}</div>}

        <div className="results-bar">
          <span>Showing <strong>{items.length}</strong> titles</span>
          {(status !== 'all' || type !== 'all' || audio !== 'all' || lang !== 'all' || search) && (
            <button
              className="link-reset"
              onClick={() => { setStatus('all'); setType('all'); setAudio('all'); setLang('all'); setSearch(''); }}
            >
              Reset Filters
            </button>
          )}
        </div>

        {loading ? (
          <div className="empty-box">Summoning shadows... loading catalog.</div>
        ) : items.length === 0 ? (
          <div className="empty-box">No anime matched your filters. Try resetting them.</div>
        ) : (
          <div className="anime-grid">
            {items.map((anime) => (
              <AnimeCard key={anime.id} anime={anime} onSelect={setSelected} />
            ))}
          </div>
        )}
      </section>

      {/* Shadow Monarch Aura Showcase */}
      <section id="aura" className="section container">
        <div className="aura-banner system-frame">
          <img
            src="/images/aura-awakening.jpg"
            alt="Sung Jinwoo Shadow Monarch Aura Awakening"
            className="aura-banner-img"
            loading="lazy"
          />
          <div className="aura-banner-overlay" />
          <div className="aura-banner-text">
            <span className="system-tag">[ S-RANK TRANSFORMATION GALLERY ]</span>
            <h2>Shadow Monarch Full Aura</h2>
            <p>
              Built to stay ultra-lightweight: a 238 KB C++17 server with live AniList GraphQL
              syncing paired with a clean React frontend. All anime cards use their original
              official posters, while Solo Leveling &amp; Sung Jinwoo define the site&apos;s theme.
            </p>
            <div className="aura-thumbs">
              <img src="/images/jinwoo-portrait.jpg" alt="Sung Jinwoo Shadow Portrait" loading="lazy" />
              <img src="/images/aura-awakening.jpg" alt="Shadow Monarch Awakening" loading="lazy" />
              <img src="/images/hero-jinwoo-aura.jpg" alt="Shadow Monarch Full Aura" loading="lazy" />
            </div>
          </div>
        </div>
      </section>

      {/* Footer */}
      <footer className="footer">
        <div className="container footer-inner">
          <div>
            <span className="brand-name">ANIWORLD</span>
            <p className="muted">Daily anime release hub · Ongoing, Completed &amp; Upcoming Series &amp; Movies.</p>
          </div>
          <div className="footer-meta">
            <span>Live Data: AniList GraphQL · C++17 Server</span>
            <span>Last Sync: {meta?.lastUpdated ? meta.lastUpdated.replace('T', ' ').slice(0, 19) : 'Live'} UTC</span>
          </div>
        </div>
      </footer>

      <AnimeModal anime={selected} onClose={() => setSelected(null)} onDelete={handleDelete} />
      <AdminModal open={adminOpen} onClose={() => setAdminOpen(false)} onCreated={handleCreated} />
      <SystemAI aiEnabled={Boolean(meta?.aiEnabled)} aiModel={meta?.aiModel} />
    </div>
  );
}
