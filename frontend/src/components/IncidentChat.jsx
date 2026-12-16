import React, { useState, useEffect, useCallback, useRef } from 'react';
import { MessageSquare, Send, ImagePlus, X } from 'lucide-react';
import { api } from '../api';

export function compressImageFile(file) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onerror = () => reject(new Error('Failed to read image file'));
    reader.onload = () => {
      const img = new Image();
      img.onerror = () => reject(new Error('Invalid image file'));
      img.onload = () => {
        const maxDim = 800;
        let { width, height } = img;
        if (width > maxDim || height > maxDim) {
          if (width > height) {
            height = Math.round((height * maxDim) / width);
            width = maxDim;
          } else {
            width = Math.round((width * maxDim) / height);
            height = maxDim;
          }
        }
        const canvas = document.createElement('canvas');
        canvas.width = width;
        canvas.height = height;
        const ctx = canvas.getContext('2d');
        ctx.drawImage(img, 0, 0, width, height);
        resolve(canvas.toDataURL('image/jpeg', 0.75));
      };
      img.src = reader.result;
    };
    reader.readAsDataURL(file);
  });
}

export default function IncidentChat({ session, emergencyId, title = 'Live Incident Chat & Photos' }) {
  const [messages, setMessages] = useState([]);
  const [text, setText] = useState('');
  const [imageData, setImageData] = useState('');
  const [sending, setSending] = useState(false);
  const [error, setError] = useState('');
  const [previewUrl, setPreviewUrl] = useState('');
  const fileRef = useRef(null);

  const loadMessages = useCallback(async () => {
    if (!emergencyId) return;
    try {
      const data = await api.listSosMessages(session.token, emergencyId);
      setMessages(data);
    } catch {
      // ignore transient poll errors
    }
  }, [session.token, emergencyId]);

  useEffect(() => {
    loadMessages();
    const timer = setInterval(loadMessages, 3000);
    return () => clearInterval(timer);
  }, [loadMessages]);

  const handleFileChange = async (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const compressed = await compressImageFile(file);
      setImageData(compressed);
      setError('');
    } catch (err) {
      setError(err.message);
    }
  };

  const handleSend = async (e) => {
    e.preventDefault();
    if (!text.trim() && !imageData) return;
    setSending(true);
    setError('');
    try {
      const updated = await api.postSosMessage(session.token, emergencyId, {
        message: text.trim(),
        image_data: imageData,
      });
      setMessages(updated);
      setText('');
      setImageData('');
      if (fileRef.current) fileRef.current.value = '';
    } catch (err) {
      setError(err.message);
    } finally {
      setSending(false);
    }
  };

  if (!emergencyId) return null;

  return (
    <div style={{ marginTop: 12, paddingTop: 12, borderTop: '1px solid var(--border)' }}>
      <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', marginBottom: 8 }}>
        <div style={{ fontWeight: 700, fontSize: '0.88rem', display: 'flex', alignItems: 'center', gap: 6 }}>
          <MessageSquare size={15} color="#38bdf8" />
          {title} (SOS #{emergencyId})
        </div>
        <span style={{ fontSize: '0.75rem', color: 'var(--muted)' }}>{messages.length} message(s)</span>
      </div>

      {error && <div className="alert-banner alert-error" style={{ padding: '6px 10px', fontSize: '0.8rem' }}>{error}</div>}

      <div
        className="list-scroll"
        style={{
          maxHeight: 210,
          background: '#090e1a',
          border: '1px solid var(--border)',
          borderRadius: 10,
          padding: 10,
          marginBottom: 10,
        }}
      >
        {messages.length === 0 ? (
          <div style={{ color: 'var(--muted)', fontSize: '0.82rem' }}>
            No chat messages or photos yet. Send an update or attach a scene photo below.
          </div>
        ) : (
          messages.map((m) => {
            const mine = m.sender_id === session.user.user_id;
            return (
              <div
                key={m.message_id}
                style={{
                  alignSelf: mine ? 'flex-end' : 'flex-start',
                  maxWidth: '88%',
                  background: mine ? 'rgba(59,130,246,0.18)' : 'var(--surface-2)',
                  border: `1px solid ${mine ? 'rgba(59,130,246,0.45)' : 'var(--border)'}`,
                  borderRadius: 10,
                  padding: '7px 10px',
                }}
              >
                <div style={{ fontSize: '0.74rem', color: 'var(--muted)', marginBottom: 3, display: 'flex', gap: 6, alignItems: 'center' }}>
                  <strong style={{ color: 'var(--text)' }}>{m.sender_name}</strong>
                  <span className={`pill ${m.sender_role}`} style={{ padding: '1px 6px', fontSize: '0.68rem' }}>
                    {m.sender_role}
                  </span>
                  <span>{m.created_at}</span>
                </div>
                {m.message && <div style={{ fontSize: '0.85rem' }}>{m.message}</div>}
                {m.image_data && (
                  <img
                    src={m.image_data}
                    alt="Incident attachment"
                    onClick={() => setPreviewUrl(m.image_data)}
                    style={{
                      marginTop: 6,
                      maxWidth: 190,
                      maxHeight: 140,
                      borderRadius: 8,
                      border: '1px solid var(--border)',
                      cursor: 'pointer',
                      display: 'block',
                    }}
                  />
                )}
              </div>
            );
          })
        )}
      </div>

      {imageData && (
        <div style={{ display: 'flex', alignItems: 'center', gap: 8, marginBottom: 8 }}>
          <img
            src={imageData}
            alt="Pending upload"
            style={{ width: 48, height: 48, objectFit: 'cover', borderRadius: 6, border: '1px solid var(--border)' }}
          />
          <span style={{ fontSize: '0.78rem', color: 'var(--muted)' }}>Photo ready to send</span>
          <button
            type="button"
            className="btn btn-sm"
            onClick={() => {
              setImageData('');
              if (fileRef.current) fileRef.current.value = '';
            }}
          >
            <X size={13} /> Remove
          </button>
        </div>
      )}

      <form onSubmit={handleSend} style={{ display: 'flex', gap: 8, alignItems: 'center' }}>
        <input
          className="input"
          value={text}
          onChange={(e) => setText(e.target.value)}
          placeholder="Type live update or instructions..."
          style={{ flex: 1 }}
        />
        <input
          ref={fileRef}
          type="file"
          accept="image/*"
          onChange={handleFileChange}
          style={{ display: 'none' }}
          id={`chat-file-${emergencyId}`}
        />
        <label
          htmlFor={`chat-file-${emergencyId}`}
          className="btn btn-sm"
          title="Attach scene photo"
          style={{ cursor: 'pointer', margin: 0 }}
        >
          <ImagePlus size={15} /> Photo
        </label>
        <button type="submit" className="btn btn-primary btn-sm" disabled={sending || (!text.trim() && !imageData)}>
          <Send size={14} /> {sending ? '...' : 'Send'}
        </button>
      </form>

      {previewUrl && (
        <div
          onClick={() => setPreviewUrl('')}
          style={{
            position: 'fixed',
            inset: 0,
            background: 'rgba(0,0,0,0.82)',
            display: 'grid',
            placeItems: 'center',
            zIndex: 2000,
            padding: 24,
          }}
        >
          <img
            src={previewUrl}
            alt="Full preview"
            style={{ maxWidth: '90vw', maxHeight: '85vh', borderRadius: 12, border: '2px solid #fff' }}
          />
        </div>
      )}
    </div>
  );
}
