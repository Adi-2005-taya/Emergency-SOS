import React, { useEffect, useRef } from 'react';
import L from 'leaflet';

const DEFAULT_CENTER = [22.5726, 88.3639];

function makeBadgeIcon(bg, label, pulse = false) {
  return L.divIcon({
    className: '',
    html: `<div style="
      background:${bg};
      color:#fff;
      font-weight:800;
      font-size:11px;
      padding:4px 7px;
      border-radius:999px;
      border:2px solid #fff;
      box-shadow:${pulse ? '0 0 0 6px rgba(239,68,68,0.32),' : ''} 0 3px 10px rgba(0,0,0,0.45);
      white-space:nowrap;
      transform:translate(-50%,-50%);
    ">${label}</div>`,
    iconSize: [0, 0],
    iconAnchor: [0, 0],
  });
}

export default function OsmMap({
  emergencies = [],
  responders = [],
  roadNetwork = null,
  selectedPin = null,
  onMapClick = null,
  showRoadGraph = true,
  height = '430px',
}) {
  const containerRef = useRef(null);
  const mapRef = useRef(null);
  const layersRef = useRef(null);
  const onMapClickRef = useRef(onMapClick);

  useEffect(() => {
    onMapClickRef.current = onMapClick;
  }, [onMapClick]);

  useEffect(() => {
    if (!containerRef.current || mapRef.current) return;

    const map = L.map(containerRef.current, {
      center: DEFAULT_CENTER,
      zoom: 13,
      zoomControl: true,
    });

    L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
      attribution: '&copy; OpenStreetMap contributors',
      maxZoom: 19,
    }).addTo(map);

    const layerGroup = L.layerGroup().addTo(map);

    map.on('click', (e) => {
      if (onMapClickRef.current) {
        onMapClickRef.current(
          Number(e.latlng.lat.toFixed(6)),
          Number(e.latlng.lng.toFixed(6))
        );
      }
    });

    mapRef.current = map;
    layersRef.current = layerGroup;

    return () => {
      map.remove();
      mapRef.current = null;
      layersRef.current = null;
    };
  }, []);

  useEffect(() => {
    const group = layersRef.current;
    if (!group) return;
    group.clearLayers();

    /* 1. Road-network graph edges & nodes */
    if (showRoadGraph && roadNetwork?.nodes?.length) {
      const nodeMap = new Map(roadNetwork.nodes.map((n) => [n.id, n]));
      (roadNetwork.edges || []).forEach((edge) => {
        const a = nodeMap.get(edge.from);
        const b = nodeMap.get(edge.to);
        if (!a || !b) return;
        L.polyline(
          [
            [a.latitude, a.longitude],
            [b.latitude, b.longitude],
          ],
          { color: '#38bdf8', weight: 2, opacity: 0.35, dashArray: '4 6' }
        ).addTo(group);
      });

      roadNetwork.nodes.forEach((n) => {
        L.circleMarker([n.latitude, n.longitude], {
          radius: 3.5,
          color: '#38bdf8',
          fillColor: '#0ea5e9',
          fillOpacity: 0.7,
          weight: 1,
        })
          .bindTooltip(`Node ${n.id}: ${n.name}`)
          .addTo(group);
      });
    }

    /* 2. Active Dijkstra routes from assignments */
    emergencies.forEach((em) => {
      const route = em.assignment?.route;
      if (Array.isArray(route) && route.length >= 2 && em.status !== 'Resolved') {
        L.polyline(route, {
          color: '#22d3ee',
          weight: 4,
          opacity: 0.9,
          dashArray: '8 6',
        })
          .bindPopup(
            `<b>Dijkstra Shortest Route</b><br/>SOS #${em.emergency_id} &rarr; ${em.assignment.responder_name}<br/>Road Distance: ${em.assignment.distance_km} km | ETA: ${em.assignment.eta_minutes} min`
          )
          .addTo(group);
      }
    });

    /* 3. Responders */
    responders.forEach((r) => {
      const color =
        r.availability === 'Available'
          ? '#10b981'
          : r.availability === 'Busy'
          ? '#f59e0b'
          : '#64748b';
      const shortType =
        r.type === 'Ambulance' ? 'AMB' : r.type === 'Fire' ? 'FIRE' : 'RESC';
      L.marker([r.latitude, r.longitude], {
        icon: makeBadgeIcon(color, `${shortType} #${r.responder_id}`),
      })
        .bindPopup(
          `<b>${r.name}</b><br/>Type: ${r.type}<br/>Status: ${r.availability}<br/>Resources Free: ${r.available_resources}`
        )
        .addTo(group);
    });

    /* 4. Emergencies */
    emergencies.forEach((em) => {
      const isResolved = em.status === 'Resolved';
      const color = isResolved
        ? '#10b981'
        : em.severity >= 4
        ? '#ef4444'
        : '#f97316';
      L.marker([em.latitude, em.longitude], {
        icon: makeBadgeIcon(color, `SOS #${em.emergency_id}`, !isResolved && em.status === 'Pending'),
      })
        .bindPopup(
          `<b>SOS #${em.emergency_id} (${em.type})</b><br/>Severity: ${em.severity}/5 | Priority: ${em.priority_score}<br/>Status: ${em.status}<br/>${em.description || ''}`
        )
        .addTo(group);
    });

    /* 5. Selected GPS Pin */
    if (selectedPin && Number.isFinite(selectedPin.lat) && Number.isFinite(selectedPin.lon)) {
      L.marker([selectedPin.lat, selectedPin.lon], {
        icon: makeBadgeIcon('#3b82f6', 'MY GPS PIN', true),
      })
        .bindPopup(`Selected Coordinates: ${selectedPin.lat}, ${selectedPin.lon}`)
        .addTo(group);
    }
  }, [emergencies, responders, roadNetwork, selectedPin, showRoadGraph]);

  return (
    <div
      ref={containerRef}
      className="map-container"
      style={{ height, cursor: onMapClick ? 'crosshair' : 'grab' }}
    />
  );
}
