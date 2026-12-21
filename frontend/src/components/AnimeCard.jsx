import React from 'react';
import { IconClock, IconGlobe, IconStar, IconBolt } from './Icons.jsx';

export default function AnimeCard({ anime, onSelect }) {
  const statusClass =
    anime.status === 'ongoing'
      ? 'badge-ongoing'
      : anime.status === 'completed'
      ? 'badge-completed'
      : 'badge-upcoming';

  const epText =
    anime.type === 'movie'
      ? `Movie · ${anime.duration}`
      : anime.status === 'upcoming'
      ? `${anime.episodes || '?'} Eps · Soon`
      : `EP ${anime.releasedEpisodes}/${anime.episodes || '?'}`;

  const totalLangs = new Set([
    ...(anime.subLanguages || []),
    ...(anime.dubLanguages || []),
  ]).size;

  return (
    <article className="anime-card" onClick={() => onSelect(anime)} role="button" tabIndex={0}
      onKeyDown={(e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); onSelect(anime); } }}>
      <div className="poster-wrap">
        <img
          src={anime.image}
          alt={anime.title}
          loading="lazy"
          referrerPolicy="no-referrer"
          className="poster-img"
        />
        <div className="poster-gradient" />

        <div className="poster-top">
          <span className={`badge ${statusClass}`}>{anime.status}</span>
          <span className="rank-badge" title={`${anime.rank}-Rank Title`}>
            {anime.rank}-RANK
          </span>
        </div>

        {anime.updatedToday && (
          <div className="today-pill">
            <IconBolt /> NEW TODAY
          </div>
        )}

        <div className="poster-bottom">
          <div className="audio-badges">
            {anime.hasSub && <span className="pill-sub">SUB</span>}
            {anime.hasDub && <span className="pill-dub">DUB</span>}
            <span className="pill-type">{anime.type}</span>
          </div>
          <div className="rating-pill">
            <IconStar /> {Number(anime.rating || 0).toFixed(1)}
          </div>
        </div>
      </div>

      <div className="card-body">
        <h3 className="card-title" title={anime.title}>{anime.title}</h3>
        <div className="card-meta">
          <span className="meta-item"><IconClock /> {epText}</span>
          <span className="meta-item"><IconGlobe /> {totalLangs} langs</span>
        </div>
        <div className="card-schedule">
          <span>{anime.releaseDay}</span>
          <span className="dot">•</span>
          <span>{anime.releaseTime}</span>
        </div>
      </div>
    </article>
  );
}
