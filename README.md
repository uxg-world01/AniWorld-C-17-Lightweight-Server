# AniWorld — Shadow Monarch Edition

An ultra-lightweight full-stack **daily anime updates** web application built with:
- **Backend:** Zero-dependency C++17 HTTP server (`backend/server.cpp`, ~208 KB binary) with POSIX sockets, built-in `.env` loader, thread-safe in-memory catalog, REST API, and static SPA serving.
- **Frontend:** Lightweight React + Vite app (`frontend/`) styled with a **Solo Leveling / Sung Jinwoo Shadow Monarch** dark aura theme and custom local artwork.

## Features
- **Daily Anime Updates** — "Updated Today" strip plus Monday–Sunday release schedule tabs.
- **Complete Metadata** — Ongoing, Completed, and Upcoming **Series & Movies**, episode progress, duration, rating, release day/time, studio, season, and synopsis.
- **SUB / DUB & Languages** — Filter by `SUB`, `DUB`, `SUB + DUB`, and specific language (English, Japanese, Hindi, Spanish, French, German, Korean, Arabic, Portuguese, Indonesian, Italian).
- **Protected Admin Updates** — Add or remove daily anime entries via the UI or REST API using `ADMIN_API_KEY` from `.env`.
- **Environment Security** — All sensitive settings live in `.env` (permissions `600`, ignored by `.gitignore`). `.env.example` provides a safe template.

## Quick Start

```bash
# 1. Build both the C++ backend and React frontend
make build

# 2. Run the lightweight C++ server (serves API + React build)
make run
```

Open `http://localhost:8080` in your browser.

## Environment Variables (`.env`)
Copy `.env.example` to `.env` if needed:
- `SITE_NAME` — Brand name (default `AniWorld`)
- `SERVER_HOST` / `SERVER_PORT` — Bind host and port (default `0.0.0.0:8080`)
- `STATIC_DIR` — Path to built React app (`frontend/dist`)
- `DATA_FILE` — JSON catalog store (`backend/data/anime.json`)
- `ADMIN_API_KEY` — Secret key required for `POST /api/admin/anime`, `PUT /api/admin/anime/:id`, and `DELETE /api/admin/anime/:id`
- `ANIME_API_BASE_URL` / `ANIME_API_KEY` / `ANIME_API_SECRET` — Placeholders for optional external anime feed integration
- `CORS_ORIGIN` — Allowed CORS origin

## REST API Endpoints
- `GET /api/health` — Server status and uptime
- `GET /api/meta` — Public counts, available languages, genres, last sync time (never exposes secrets)
- `GET /api/daily` — Today's updates and weekday release schedule
- `GET /api/anime?status=&type=&audio=&lang=&genre=&q=&sort=` — Filtered anime catalog
- `GET /api/anime/:id` — Single anime detail
- `POST /api/admin/anime` — Add daily anime update (requires `X-API-Key` header matching `ADMIN_API_KEY`)
- `PUT /api/admin/anime/:id` — Update anime entry (requires `X-API-Key`)
- `DELETE /api/admin/anime/:id` — Delete anime entry (requires `X-API-Key`)
