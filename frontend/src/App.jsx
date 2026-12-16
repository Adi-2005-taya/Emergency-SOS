import React, { useState, useEffect } from 'react';
import { ShieldAlert, LogOut, Radio, UserPlus, LogIn } from 'lucide-react';
import { api } from './api';
import CitizenPortal from './components/CitizenPortal';
import ResponderPortal from './components/ResponderPortal';
import AdminDashboard from './components/AdminDashboard';

const DEMO_ACCOUNTS = [
  { label: 'Citizen: Aarav Sen', phone: '9000000101', pin: '1234', role: 'citizen' },
  { label: 'Responder: Ambulance Alpha-1', phone: '9000000201', pin: '1234', role: 'responder' },
  { label: 'Responder: Ambulance Bravo-2', phone: '9000000202', pin: '1234', role: 'responder' },
  { label: 'Responder: Fire Engine F-10', phone: '9000000203', pin: '1234', role: 'responder' },
  { label: 'Responder: Rescue Squad R-01', phone: '9000000205', pin: '1234', role: 'responder' },
  { label: 'Admin: Command Center', phone: '9000000999', pin: '1234', role: 'admin' },
];

export default function App() {
  const [session, setSession] = useState(() => {
    try {
      const saved = localStorage.getItem('sos_session');
      return saved ? JSON.parse(saved) : null;
    } catch {
      return null;
    }
  });
  const [roadNetwork, setRoadNetwork] = useState(null);
  const [backendStatus, setBackendStatus] = useState('checking');

  const [mode, setMode] = useState('login');
  const [name, setName] = useState('');
  const [phone, setPhone] = useState('9000000101');
  const [pin, setPin] = useState('1234');
  const [error, setError] = useState('');
  const [loading, setLoading] = useState(false);

  useEffect(() => {
    api
      .health()
      .then((res) => setBackendStatus(res?.mode === 'demo' ? 'demo' : 'online'))
      .catch(() => setBackendStatus('offline'));

    api
      .getRoadNetwork()
      .then((net) => setRoadNetwork(net))
      .catch(() => {});
  }, []);

  const persistSession = (data) => {
    const next = {
      token: data.user.token,
      user: data.user,
      responder_id: data.responder_id || null,
    };
    setSession(next);
    localStorage.setItem('sos_session', JSON.stringify(next));
  };

  const handleLogin = async (loginPhone, loginPin) => {
    setLoading(true);
    setError('');
    try {
      const data = await api.login(loginPhone, loginPin);
      persistSession(data);
      setBackendStatus('online');
    } catch (err) {
      setError(err.message);
    } finally {
      setLoading(false);
    }
  };

  const handleRegister = async (e) => {
    e.preventDefault();
    setLoading(true);
    setError('');
    try {
      const data = await api.register({ name, phone, pin, role: 'citizen' });
      persistSession(data);
    } catch (err) {
      setError(err.message);
    } finally {
      setLoading(false);
    }
  };

  const handleLogout = () => {
    setSession(null);
    localStorage.removeItem('sos_session');
  };

  if (!session) {
    return (
      <div className="login-shell">
        <div className="login-card">
          <div>
            <div className="brand" style={{ marginBottom: 18 }}>
              <div className="brand-badge">SOS</div>
              <div>
                <h1>Emergency SOS &amp; Resource Coordination</h1>
                <small>C Backend &bull; SQLite &bull; OpenStreetMap &bull; React.js</small>
              </div>
            </div>

            <p style={{ color: 'var(--muted)', fontSize: '0.88rem', marginBottom: 16 }}>
              Algorithmic dispatch powered by a Binary Max-Heap Priority Queue, FIFO Request Queue,
              Haversine geometry, Dijkstra shortest road paths, and Greedy responder allocation.
            </p>

            <div style={{ marginBottom: 14 }}>
              <span className="pill">
                <Radio
                  size={13}
                  color={
                    backendStatus === 'online'
                      ? '#10b981'
                      : backendStatus === 'demo'
                      ? '#38bdf8'
                      : '#ef4444'
                  }
                />
                {backendStatus === 'online'
                  ? 'C Backend API: Connected (Port 8080)'
                  : backendStatus === 'demo'
                  ? 'Standalone Browser Demo (Local Storage)'
                  : `C Backend API: ${backendStatus}`}
              </span>
            </div>

            <div style={{ fontSize: '0.82rem', fontWeight: 700, color: 'var(--muted)', marginBottom: 8 }}>
              QUICK ROLE DEMO SIGN-IN (PIN: 1234)
            </div>
            {DEMO_ACCOUNTS.map((acc) => (
              <button
                key={acc.phone}
                className="demo-btn"
                disabled={loading}
                onClick={() => handleLogin(acc.phone, acc.pin)}
              >
                <span>{acc.label}</span>
                <span className={`pill ${acc.role}`}>{acc.role}</span>
              </button>
            ))}
          </div>

          <div>
            <div style={{ display: 'flex', gap: 8, marginBottom: 16 }}>
              <button
                className={`btn btn-sm ${mode === 'login' ? 'btn-primary' : ''}`}
                onClick={() => { setMode('login'); setError(''); }}
              >
                <LogIn size={14} /> Sign In
              </button>
              <button
                className={`btn btn-sm ${mode === 'register' ? 'btn-primary' : ''}`}
                onClick={() => { setMode('register'); setError(''); }}
              >
                <UserPlus size={14} /> Register Citizen
              </button>
            </div>

            {error && <div className="alert-banner alert-error">{error}</div>}

            {mode === 'login' ? (
              <form
                onSubmit={(e) => {
                  e.preventDefault();
                  handleLogin(phone, pin);
                }}
              >
                <div className="field">
                  <label>Phone Number</label>
                  <input
                    className="input"
                    value={phone}
                    onChange={(e) => setPhone(e.target.value)}
                    placeholder="e.g. 9000000101"
                    required
                  />
                </div>
                <div className="field">
                  <label>PIN</label>
                  <input
                    className="input"
                    type="password"
                    value={pin}
                    onChange={(e) => setPin(e.target.value)}
                    required
                  />
                </div>
                <button type="submit" className="btn btn-primary" style={{ width: '100%' }} disabled={loading}>
                  {loading ? 'Signing in...' : 'Sign In'}
                </button>
              </form>
            ) : (
              <form onSubmit={handleRegister}>
                <div className="field">
                  <label>Full Name</label>
                  <input
                    className="input"
                    value={name}
                    onChange={(e) => setName(e.target.value)}
                    placeholder="Citizen name"
                    required
                  />
                </div>
                <div className="field">
                  <label>Phone Number</label>
                  <input
                    className="input"
                    value={phone}
                    onChange={(e) => setPhone(e.target.value)}
                    placeholder="Unique phone number"
                    required
                  />
                </div>
                <div className="field">
                  <label>PIN</label>
                  <input
                    className="input"
                    type="password"
                    value={pin}
                    onChange={(e) => setPin(e.target.value)}
                    required
                  />
                </div>
                <button type="submit" className="btn btn-success" style={{ width: '100%' }} disabled={loading}>
                  {loading ? 'Creating Account...' : 'Create Citizen Account'}
                </button>
              </form>
            )}
          </div>
        </div>
      </div>
    );
  }

  return (
    <div className="app-shell">
      <header className="topbar">
        <div className="brand">
          <div className="brand-badge">
            <ShieldAlert size={18} />
          </div>
          <div>
            <h1>Emergency SOS &amp; Resource Coordination Platform</h1>
            <small>Priority Queue &bull; Dijkstra Routing &bull; Greedy Allocation &bull; SQLite</small>
          </div>
        </div>

        <div className="topbar-right">
          <span className={`pill ${session.user.role}`}>
            {session.user.role.toUpperCase()}: {session.user.name}
          </span>
          <button className="btn btn-sm" onClick={handleLogout}>
            <LogOut size={14} /> Switch Role / Logout
          </button>
        </div>
      </header>

      <main className="main-content">
        {session.user.role === 'citizen' && (
          <CitizenPortal session={session} roadNetwork={roadNetwork} />
        )}
        {session.user.role === 'responder' && (
          <ResponderPortal session={session} roadNetwork={roadNetwork} />
        )}
        {session.user.role === 'admin' && (
          <AdminDashboard session={session} roadNetwork={roadNetwork} />
        )}
      </main>
    </div>
  );
}
