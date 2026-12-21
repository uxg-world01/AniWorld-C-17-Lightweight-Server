import React, { useEffect } from 'react';
import { IconClose, IconStar, IconClock, IconGlobe, IconTrash, IconBolt } from './Icons.jsx';

export default function AnimeModal({ anime, onClose, onDelete }) {
  useEffect(() => {
    if (!anime) return;
    const onKey = (e) => { if (e.key === 'Escape') onClose(); };
    window.addEventListener('keydown', onKey);
    document.body.style.overflow = 'hidden';
    return () => {
      window.removeEventListener('keydown', onKey);
      document.body.style.overflow = '';
    };
  }, [anime, onClose]);

  if (!anime) return null;

  const statusClass =
    anime.status === 'ongoing'
      ? 'badge-ongoing'
      : anime.status === 'completed'
      ? 'badge-completed'
      : 'badge-upcoming';

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="modal-window system-frame" onClick={(e) => e.stopPropagation()}>
        <button className="modal-close" onClick={onClose} aria-label="Close modal">
          <IconClose />
        </button>

        <div className="modal-banner">
          <img
            src={anime.banner || anime.image}
            alt={anime.title}
            referrerPolicy="no-referrer"
            className="modal-banner-img"
          />
          <div className="modal-banner-overlay" />
          <div className="modal-hero-info">
            <img
              src={anime.image}
              alt={anime.title}
              referrerPolicy="no-referrer"
              className="modal-poster"
            />
            <div className="modal-title-block">
              <div className="modal-badges">
                <span className={`badge ${statusClass}`}>{anime.status}</span>
                <span className="pill-type">{anime.type}</span>
                <span className="rank-badge">{anime.rank}-RANK</span>
                {anime.updatedToday && (
                  <span className="today-inline"><IconBolt /> Updated Today</span>
                )}
              </div>
              <h2>{anime.title}</h2>
              {anime.japaneseTitle && <p className="jp-title">{anime.japaneseTitle}</p>}
              <div className="modal-quick-stats">
                <span><IconStar /> {Number(anime.rating || 0).toFixed(1)} / 10</span>
                <span><IconClock /> {anime.type === 'movie' ? anime.duration : `${anime.releasedEpisodes}/${anime.episodes || '?'} eps · ${anime.duration}`}</span>
                <span>{anime.season} {anime.year}</span>
              </div>
            </div>
          </div>
        </div>

        <div className="modal-content">
          <p className="modal-synopsis">{anime.synopsis}</p>

          <div className="info-grid">
            <div className="info-box">
              <span className="info-label">Release Schedule</span>
              <span className="info-val">{anime.releaseDay} · {anime.releaseTime}</span>
            </div>
            <div className="info-box">
              <span className="info-label">Release Date</span>
              <span className="info-val">{anime.releaseDate || 'TBA'}</span>
            </div>
            <div className="info-box">
              <span className="info-label">Studio</span>
              <span className="info-val">{anime.studio}</span>
            </div>
            <div className="info-box">
              <span className="info-label">Audio Availability</span>
              <span className="info-val">
                {anime.hasSub && anime.hasDub
                  ? 'SUB & DUB Available'
                  : anime.hasSub
                  ? 'SUB Only'
                  : anime.hasDub
                  ? 'DUB Only'
                  : 'TBA'}
              </span>
            </div>
          </div>

          <div className="lang-section">
            <div className="lang-group">
              <h4><IconGlobe /> Subtitle Languages ({(anime.subLanguages || []).length})</h4>
              <div className="chip-list">
                {(anime.subLanguages || []).length > 0 ? (
                  anime.subLanguages.map((lang) => (
                    <span key={lang} className="lang-chip sub-chip">{lang}</span>
                  ))
                ) : (
                  <span className="muted">Not announced yet</span>
                )}
              </div>
            </div>

            <div className="lang-group">
              <h4><IconGlobe /> Dub Audio Languages ({(anime.dubLanguages || []).length})</h4>
              <div className="chip-list">
                {(anime.dubLanguages || []).length > 0 ? (
                  anime.dubLanguages.map((lang) => (
                    <span key={lang} className="lang-chip dub-chip">{lang}</span>
                  ))
                ) : (
                  <span className="muted">SUB only — no dub released yet</span>
                )}
              </div>
            </div>
          </div>

          <div className="genre-row">
            {(anime.genres || []).map((g) => (
              <span key={g} className="genre-tag">{g}</span>
            ))}
          </div>

          <div className="modal-footer-actions">
            <button className="btn-secondary" onClick={() => onDelete(anime)}>
              <IconTrash /> Remove (Admin)
            </button>
            <button className="btn-primary" onClick={onClose}>Close Window</button>
          </div>
        </div>
      </div>
    </div>
  );
}
