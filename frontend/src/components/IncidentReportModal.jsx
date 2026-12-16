import React, { useEffect, useState } from 'react';
import { Printer, X } from 'lucide-react';
import { api } from '../api';

export default function IncidentReportModal({ session, emergencyId, onClose }) {
  const [detail, setDetail] = useState(null);
  const [messages, setMessages] = useState([]);
  const [error, setError] = useState('');

  useEffect(() => {
    if (!emergencyId) return;
    let active = true;
    Promise.all([
      api.getSosDetail(session.token, emergencyId),
      api.listSosMessages(session.token, emergencyId),
    ])
      .then(([d, msgs]) => {
        if (!active) return;
        setDetail(d);
        setMessages(msgs);
      })
      .catch((err) => {
        if (active) setError(err.message);
      });
    return () => {
      active = false;
    };
  }, [session.token, emergencyId]);

  if (!emergencyId) return null;

  return (
    <div className="print-modal-backdrop" onClick={onClose}>
      <div className="print-modal-sheet" onClick={(e) => e.stopPropagation()}>
        <div className="no-print" style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 14 }}>
          <strong>Incident Dossier Preview — SOS #{emergencyId}</strong>
          <div style={{ display: 'flex', gap: 8 }}>
            <button className="btn btn-primary btn-sm" onClick={() => window.print()}>
              <Printer size={14} /> Print / Save as PDF
            </button>
            <button className="btn btn-sm" onClick={onClose}>
              <X size={14} /> Close
            </button>
          </div>
        </div>

        {error && <div className="alert-banner alert-error">{error}</div>}

        {!detail ? (
          <div>Loading incident dossier...</div>
        ) : (
          <div className="dossier-body">
            <div style={{ borderBottom: '2px solid #cbd5e1', paddingBottom: 10, marginBottom: 14 }}>
              <h2 style={{ margin: 0 }}>Emergency SOS Incident Dossier — #{detail.emergency_id}</h2>
              <div style={{ fontSize: '0.85rem', color: '#475569' }}>
                Generated: {new Date().toISOString()} &bull; Platform: Emergency SOS &amp; Resource Coordination
              </div>
            </div>

            <div className="dossier-grid">
              <div>
                <strong>Incident Type:</strong> {detail.type}
              </div>
              <div>
                <strong>Status:</strong> {detail.status}
              </div>
              <div>
                <strong>Severity / Urgency:</strong> {detail.severity}/5 &bull; {detail.urgency}/5
              </div>
              <div>
                <strong>Priority Score:</strong> {detail.priority_score}
              </div>
              <div>
                <strong>Citizen:</strong> {detail.user_name} ({detail.user_phone})
              </div>
              <div>
                <strong>GPS Coordinates:</strong> {detail.latitude}, {detail.longitude}
              </div>
              <div>
                <strong>Created At:</strong> {detail.created_at}
              </div>
              <div>
                <strong>Resolved At:</strong> {detail.resolved_at || 'Active / Pending'}
              </div>
            </div>

            <div style={{ margin: '12px 0' }}>
              <strong>Description:</strong> {detail.description || 'N/A'}
            </div>

            <div style={{ margin: '14px 0', padding: 10, background: '#f8fafc', border: '1px solid #cbd5e1', borderRadius: 8 }}>
              <strong>Responder Assignment &amp; Dijkstra Routing</strong>
              {detail.assignment ? (
                <div style={{ fontSize: '0.9rem', marginTop: 4 }}>
                  Unit: <strong>{detail.assignment.responder_name}</strong> &bull; Road Distance:{' '}
                  <strong>{detail.assignment.distance_km} km</strong> &bull; Estimated ETA:{' '}
                  <strong>{detail.assignment.eta_minutes} min</strong> &bull; Assignment Status:{' '}
                  <strong>{detail.assignment.status}</strong>
                </div>
              ) : (
                <div style={{ fontSize: '0.9rem', marginTop: 4 }}>No responder assigned.</div>
              )}
            </div>

            <div style={{ margin: '14px 0' }}>
              <strong>Status Lifecycle Timeline ({(detail.status_history || []).length})</strong>
              <ul style={{ margin: '6px 0 0 18px', padding: 0, fontSize: '0.88rem' }}>
                {(detail.status_history || []).map((h) => (
                  <li key={h.history_id} style={{ marginBottom: 4 }}>
                    <strong>{h.status}</strong> ({h.updated_at}) — {h.note}
                  </li>
                ))}
              </ul>
            </div>

            <div style={{ margin: '14px 0' }}>
              <strong>Incident Chat &amp; Photo Attachments ({messages.length})</strong>
              {messages.length === 0 ? (
                <div style={{ fontSize: '0.88rem', color: '#475569', marginTop: 4 }}>No messages or photos recorded.</div>
              ) : (
                <div style={{ display: 'flex', flexDirection: 'column', gap: 8, marginTop: 6 }}>
                  {messages.map((m) => (
                    <div key={m.message_id} style={{ padding: 8, border: '1px solid #cbd5e1', borderRadius: 6, fontSize: '0.86rem' }}>
                      <div>
                        <strong>{m.sender_name}</strong> ({m.sender_role}) &bull; {m.created_at}
                      </div>
                      {m.message && <div style={{ marginTop: 2 }}>{m.message}</div>}
                      {m.image_data && (
                        <img
                          src={m.image_data}
                          alt="Incident evidence"
                          style={{ marginTop: 6, maxWidth: 260, maxHeight: 180, borderRadius: 6, border: '1px solid #cbd5e1' }}
                        />
                      )}
                    </div>
                  ))}
                </div>
              )}
            </div>
          </div>
        )}
      </div>
    </div>
  );
}
