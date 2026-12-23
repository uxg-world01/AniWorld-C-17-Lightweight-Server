import React, { useState } from 'react';
import { askSystemAI } from '../api.js';
import { IconBolt, IconClose } from './Icons.jsx';

const QUICK_PROMPTS = [
  'What anime airs today?',
  'Best S-Rank ongoing series?',
  'Movies with Hindi dub?',
  'Top upcoming hype titles?',
];

export default function SystemAI({ aiEnabled, aiModel }) {
  const [open, setOpen] = useState(false);
  const [input, setInput] = useState('');
  const [loading, setLoading] = useState(false);
  const [messages, setMessages] = useState([
    {
      role: 'system',
      text: '[SYSTEM AI ONLINE] Ask me anything about AniWorld’s live anime catalog — today’s releases, SUB/DUB availability, languages, movies, or S-Rank picks.',
    },
  ]);

  const send = async (text) => {
    const prompt = (text ?? input).trim();
    if (!prompt || loading) return;
    setInput('');
    setMessages((prev) => [...prev, { role: 'user', text: prompt }]);
    setLoading(true);
    try {
      const data = await askSystemAI(prompt);
      setMessages((prev) => [...prev, { role: 'ai', text: data.reply }]);
    } catch (err) {
      setMessages((prev) => [...prev, { role: 'error', text: err.message }]);
    } finally {
      setLoading(false);
    }
  };

  return (
    <>
      <button
        className="ai-fab"
        onClick={() => setOpen((v) => !v)}
        aria-label="Toggle System AI Assistant"
        title="Ask AniWorld System AI (Gemini)"
      >
        <IconBolt />
        <span>System AI</span>
      </button>

      {open && (
        <aside className="ai-drawer system-frame" role="dialog" aria-label="AniWorld System AI">
          <div className="ai-header">
            <div>
              <span className="system-tag">[ GEMINI · {aiModel || 'gemini-helium'} ]</span>
              <h3>System AI Guide</h3>
            </div>
            <button className="ai-close" onClick={() => setOpen(false)} aria-label="Close System AI">
              <IconClose />
            </button>
          </div>

          {!aiEnabled && (
            <div className="ai-key-banner">
              Add <code>GEMINI_API_KEY</code> to your server <code>.env</code> and restart to activate live Gemini answers.
            </div>
          )}

          <div className="ai-messages">
            {messages.map((m, i) => (
              <div key={i} className={`ai-msg ai-msg-${m.role}`}>
                {m.text}
              </div>
            ))}
            {loading && <div className="ai-msg ai-msg-system">Scanning live catalog...</div>}
          </div>

          <div className="ai-chips">
            {QUICK_PROMPTS.map((q) => (
              <button key={q} className="ai-chip" onClick={() => send(q)} disabled={loading}>
                {q}
              </button>
            ))}
          </div>

          <form
            className="ai-input-row"
            onSubmit={(e) => {
              e.preventDefault();
              send();
            }}
          >
            <input
              value={input}
              onChange={(e) => setInput(e.target.value)}
              placeholder="Ask for anime picks, dub langs..."
              maxLength={1000}
            />
            <button type="submit" className="btn-primary btn-sm" disabled={loading || !input.trim()}>
              Ask
            </button>
          </form>
        </aside>
      )}
    </>
  );
}
