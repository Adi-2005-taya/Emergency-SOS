const API_BASE = '/api';

async function request(path, options = {}, token = '') {
  const headers = {
    'Content-Type': 'application/json',
    ...(options.headers || {}),
  };
  if (token) {
    headers['Authorization'] = `Bearer ${token}`;
  }

  const res = await fetch(`${API_BASE}${path}`, {
    ...options,
    headers,
  });

  const contentType = res.headers.get('content-type') || '';
  if (contentType.includes('text/csv')) {
    const text = await res.text();
    if (!res.ok) throw new Error(text || `HTTP ${res.status}`);
    return text;
  }

  const data = await res.json().catch(() => ({}));
  if (!res.ok) {
    throw new Error(data.error || data.message || `Request failed (${res.status})`);
  }
  return data;
}

export const api = {
  health: () => request('/health'),
  login: (phone, pin) =>
    request('/auth/login', { method: 'POST', body: JSON.stringify({ phone, pin }) }),
  register: (payload) =>
    request('/auth/register', { method: 'POST', body: JSON.stringify(payload) }),
  me: (token) => request('/auth/me', {}, token),

  getRoadNetwork: () => request('/road-network'),

  submitSos: (token, payload) =>
    request('/sos', { method: 'POST', body: JSON.stringify(payload) }, token),
  listSos: (token, query = '') =>
    request(`/sos${query ? `?${query}` : ''}`, {}, token),
  getSosDetail: (token, id) => request(`/sos/${id}`, {}, token),
  deleteSos: (token, id) => request(`/sos/${id}`, { method: 'DELETE' }, token),
  listSosMessages: (token, id) => request(`/sos/${id}/messages`, {}, token),
  postSosMessage: (token, id, payload) =>
    request(`/sos/${id}/messages`, { method: 'POST', body: JSON.stringify(payload) }, token),
  updateSosStatus: (token, id, status, note = '') =>
    request(
      `/sos/${id}/status`,
      { method: 'PATCH', body: JSON.stringify({ status, note }) },
      token
    ),

  listResponders: (token) => request('/responders', {}, token),
  updateResponderLocation: (token, payload) =>
    request('/responders/location', { method: 'POST', body: JSON.stringify(payload) }, token),
  updateResponderAvailability: (token, responderId, availability) =>
    request(
      `/responders/${responderId}/availability`,
      { method: 'PATCH', body: JSON.stringify({ availability }) },
      token
    ),

  listAssignments: (token) => request('/assignments', {}, token),
  createAssignment: (token, payload) =>
    request('/assignments', { method: 'POST', body: JSON.stringify(payload) }, token),
  autoDispatchAll: (token) =>
    request('/assignments/auto', { method: 'POST', body: JSON.stringify({}) }, token),
  actOnAssignment: (token, assignmentId, action) =>
    request(
      `/assignments/${assignmentId}`,
      { method: 'PATCH', body: JSON.stringify({ action }) },
      token
    ),

  getDashboard: (token) => request('/admin/dashboard', {}, token),
  getReport: (token, period = 'all', format = 'json') =>
    request(`/admin/reports?period=${encodeURIComponent(period)}&format=${encodeURIComponent(format)}`, {}, token),
  getNotifications: (token) => request('/notifications', {}, token),

  listContacts: (token) => request('/contacts', {}, token),
  addContact: (token, payload) =>
    request('/contacts', { method: 'POST', body: JSON.stringify(payload) }, token),
  deleteContact: (token, contactId) =>
    request(`/contacts/${contactId}`, { method: 'DELETE' }, token),
};
