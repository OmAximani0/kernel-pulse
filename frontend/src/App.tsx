import React, { useState, useEffect, useRef } from 'react';
import {
  Activity,
  AlertTriangle,
  CheckCircle2,
  Cpu,
  Database,
  Layers,
  Pause,
  Play,
  PlusCircle,
  RefreshCw,
  Server,
  ShieldAlert,
  Zap,
} from 'lucide-react';
import { Service, IncidentEvent, DriverStats, BufferInfo, SystemHealth } from './types';

export default function App() {
  const [services, setServices] = useState<Service[]>([]);
  const [events, setEvents] = useState<IncidentEvent[]>([]);
  const [stats, setStats] = useState<DriverStats | null>(null);
  const [bufferInfo, setBufferInfo] = useState<BufferInfo | null>(null);
  const [health, setHealth] = useState<SystemHealth | null>(null);
  const [wsConnected, setWsConnected] = useState(false);
  const [activeTab, setActiveTab] = useState<'overview' | 'services' | 'events' | 'analytics' | 'config'>('overview');
  const [actionLoading, setActionLoading] = useState<Record<number, boolean>>({});

  // New Service Modal
  const [showModal, setShowModal] = useState(false);
  const [newServiceName, setNewServiceName] = useState('');
  const [newServiceTimeout, setNewServiceTimeout] = useState('7000');
  const [newServiceMetricThreshold, setNewServiceMetricThreshold] = useState('0');
  const [enableThresholdCheck, setEnableThresholdCheck] = useState(false);

  const eventsEndRef = useRef<HTMLDivElement>(null);

  // Fetch initial telemetry
  const fetchData = async () => {
    try {
      const [healthRes, servicesRes, statsRes, bufferRes, eventsRes] = await Promise.all([
        fetch('/api/health').then((r) => r.json()),
        fetch('/api/services').then((r) => r.json()),
        fetch('/api/stats').then((r) => r.json()),
        fetch('/api/buffer').then((r) => r.json()),
        fetch('/api/events?limit=50').then((r) => r.json()),
      ]);

      setHealth(healthRes);
      setServices(servicesRes);
      setStats(statsRes);
      setBufferInfo(bufferRes);
      if (Array.isArray(eventsRes)) {
        setEvents(eventsRes.reverse());
      }
    } catch (err) {
      console.error('Error fetching data:', err);
    }
  };

  useEffect(() => {
    fetchData();
    const interval = setInterval(fetchData, 2000);
    return () => clearInterval(interval);
  }, []);

  // WebSocket Connection
  useEffect(() => {
    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    const wsUrl = `${protocol}//${window.location.host}/ws/events`;
    let ws: WebSocket;

    function connect() {
      ws = new WebSocket(wsUrl);

      ws.onopen = () => {
        setWsConnected(true);
      };

      ws.onmessage = (e) => {
        try {
          const event: IncidentEvent = JSON.parse(e.data);
          setEvents((prev) => [event, ...prev.slice(0, 99)]);
          // Trigger immediate data refresh on event
          fetchData();
        } catch (err) {
          console.error('Error parsing WS message:', err);
        }
      };

      ws.onclose = () => {
        setWsConnected(false);
        setTimeout(connect, 3000);
      };

      ws.onerror = () => {
        ws.close();
      };
    }

    connect();
    return () => ws?.close();
  }, []);

  const handleStopHeartbeat = async (serviceId: number) => {
    setActionLoading((prev) => ({ ...prev, [serviceId]: true }));
    try {
      await fetch(`/api/services/${serviceId}/stop`, { method: 'POST' });
      await fetchData();
    } catch (err) {
      console.error('Stop error:', err);
    } finally {
      setActionLoading((prev) => ({ ...prev, [serviceId]: false }));
    }
  };

  const handleResumeHeartbeat = async (serviceId: number) => {
    setActionLoading((prev) => ({ ...prev, [serviceId]: true }));
    try {
      await fetch(`/api/services/${serviceId}/resume`, { method: 'POST' });
      await fetchData();
    } catch (err) {
      console.error('Resume error:', err);
    } finally {
      setActionLoading((prev) => ({ ...prev, [serviceId]: false }));
    }
  };

  const handleRegisterService = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!newServiceName.trim()) return;

    let mask = 1; // KP_MON_HEARTBEAT
    if (enableThresholdCheck) mask |= 2; // KP_MON_METRIC_THRESHOLD

    try {
      const res = await fetch('/api/services', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          name: newServiceName,
          timeout_ms: parseInt(newServiceTimeout, 10),
          monitor_mask: mask,
          metric_threshold: enableThresholdCheck ? parseInt(newServiceMetricThreshold, 10) : 0,
        }),
      });

      if (res.ok) {
        setShowModal(false);
        setNewServiceName('');
        setNewServiceTimeout('7000');
        setNewServiceMetricThreshold('0');
        setEnableThresholdCheck(false);
        await fetchData();
      }
    } catch (err) {
      console.error('Register error:', err);
    }
  };

  return (
    <div className="min-h-screen bg-[#0B0F19] text-gray-200">
      {/* Top Navbar */}
      <header className="border-b border-gray-800 bg-gray-900/60 backdrop-blur sticky top-0 z-30 px-6 py-4 flex items-center justify-between">
        <div className="flex items-center space-x-3">
          <div className="bg-blue-600/20 text-blue-400 p-2 rounded-lg border border-blue-500/30">
            <Activity className="w-6 h-6 animate-pulse text-blue-400" />
          </div>
          <div>
            <h1 className="text-xl font-bold tracking-tight text-white flex items-center gap-2">
              KernelPulse
              <span className="text-xs font-mono font-medium bg-blue-950 text-blue-400 border border-blue-800 px-2 py-0.5 rounded">
                /dev/kernelpulse
              </span>
            </h1>
            <p className="text-xs text-gray-400">Linux Kernel Service Health Monitor (22EC756)</p>
          </div>
        </div>

        <div className="flex items-center space-x-4">
          {/* Driver Status Pill */}
          <div className="flex items-center gap-2 bg-gray-800/80 px-3 py-1.5 rounded-full border border-gray-700 text-xs font-medium">
            <span
              className={`w-2.5 h-2.5 rounded-full ${
                health?.driver_available ? 'bg-emerald-400 shadow-[0_0_8px_#10B981]' : 'bg-amber-400'
              }`}
            />
            <span>{health?.driver_available ? 'Kernel Driver ACTIVE' : 'Mock Simulator Mode'}</span>
          </div>

          {/* WebSocket Status Pill */}
          <div className="flex items-center gap-2 bg-gray-800/80 px-3 py-1.5 rounded-full border border-gray-700 text-xs font-medium">
            <span
              className={`w-2.5 h-2.5 rounded-full ${
                wsConnected ? 'bg-emerald-400 shadow-[0_0_8px_#10B981]' : 'bg-red-400'
              }`}
            />
            <span>{wsConnected ? 'Live WS Connected' : 'Reconnecting...'}</span>
          </div>

          <button
            onClick={() => setShowModal(true)}
            className="flex items-center gap-2 bg-blue-600 hover:bg-blue-500 text-white px-3.5 py-1.5 rounded-lg text-xs font-semibold shadow-md transition"
          >
            <PlusCircle className="w-4 h-4" />
            Register Service
          </button>
        </div>
      </header>

      {/* Main Container */}
      <div className="max-w-7xl mx-auto px-6 py-6 space-y-6">
        {/* Navigation Tabs */}
        <div className="flex space-x-2 border-b border-gray-800 pb-3">
          {(
            [
              { id: 'overview', label: 'Overview', icon: Layers },
              { id: 'services', label: 'Service Monitoring', icon: Server },
              { id: 'events', label: 'Incident Timeline', icon: ShieldAlert },
              { id: 'analytics', label: 'Analytics & Ring Buffer', icon: Cpu },
            ] as const
          ).map((tab) => {
            const Icon = tab.icon;
            const isActive = activeTab === tab.id;
            return (
              <button
                key={tab.id}
                onClick={() => setActiveTab(tab.id)}
                className={`flex items-center gap-2 px-4 py-2 rounded-lg text-sm font-medium transition ${
                  isActive
                    ? 'bg-blue-600 text-white shadow-lg shadow-blue-500/20'
                    : 'text-gray-400 hover:text-white hover:bg-gray-800/60'
                }`}
              >
                <Icon className="w-4 h-4" />
                {tab.label}
              </button>
            );
          })}
        </div>

        {/* TAB 1: OVERVIEW */}
        {activeTab === 'overview' && (
          <div className="space-y-6">
            {/* Stat Cards Grid */}
            <div className="grid grid-cols-1 md:grid-cols-4 gap-4">
              <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow-sm">
                <div className="flex items-center justify-between text-gray-400 mb-2">
                  <span className="text-xs uppercase font-semibold tracking-wider">Total Services</span>
                  <Server className="w-5 h-5 text-blue-400" />
                </div>
                <div className="text-3xl font-extrabold text-white">{services.length}</div>
                <div className="text-xs text-gray-400 mt-1">Managed by driver registry</div>
              </div>

              <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow-sm">
                <div className="flex items-center justify-between text-gray-400 mb-2">
                  <span className="text-xs uppercase font-semibold tracking-wider">Healthy Services</span>
                  <CheckCircle2 className="w-5 h-5 text-emerald-400" />
                </div>
                <div className="text-3xl font-extrabold text-emerald-400">
                  {services.filter((s) => s.state === 'HEALTHY').length}
                </div>
                <div className="text-xs text-gray-400 mt-1">Active periodic heartbeats</div>
              </div>

              <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow-sm">
                <div className="flex items-center justify-between text-gray-400 mb-2">
                  <span className="text-xs uppercase font-semibold tracking-wider">Failed / Incidents</span>
                  <AlertTriangle className="w-5 h-5 text-red-400" />
                </div>
                <div className="text-3xl font-extrabold text-red-400">
                  {services.filter((s) => s.state === 'FAILED').length}
                </div>
                <div className="text-xs text-gray-400 mt-1">Missed kernel deadlines</div>
              </div>

              <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow-sm">
                <div className="flex items-center justify-between text-gray-400 mb-2">
                  <span className="text-xs uppercase font-semibold tracking-wider">Total Heartbeats</span>
                  <Zap className="w-5 h-5 text-amber-400" />
                </div>
                <div className="text-3xl font-extrabold text-white">{stats?.total_heartbeats ?? 0}</div>
                <div className="text-xs text-gray-400 mt-1">Processed by driver write()</div>
              </div>
            </div>

            {/* Live Service Grid Cards */}
            <div className="space-y-4">
              <div className="flex items-center justify-between">
                <h2 className="text-lg font-bold text-white flex items-center gap-2">
                  <Server className="w-5 h-5 text-blue-400" />
                  Live Monitored Services
                </h2>
                <button
                  onClick={fetchData}
                  className="text-xs text-gray-400 hover:text-white flex items-center gap-1.5 bg-gray-800 px-3 py-1.5 rounded-lg border border-gray-700"
                >
                  <RefreshCw className="w-3.5 h-3.5" /> Refresh
                </button>
              </div>

              <div className="grid grid-cols-1 md:grid-cols-3 gap-5">
                {services.map((svc) => {
                  const isHealthy = svc.state === 'HEALTHY';
                  const isFailed = svc.state === 'FAILED';
                  const isDegraded = svc.state === 'DEGRADED';
                  const loading = actionLoading[svc.service_id] ?? false;

                  return (
                    <div
                      key={svc.service_id}
                      className={`bg-gray-900 border rounded-xl p-5 relative overflow-hidden transition shadow-lg ${
                        isFailed
                          ? 'border-red-500/60 bg-red-950/20'
                          : isDegraded
                          ? 'border-amber-500/60 bg-amber-950/20'
                          : 'border-gray-800 hover:border-blue-500/40'
                      }`}
                    >
                      {/* Status Accent Bar */}
                      <div
                        className={`absolute top-0 left-0 right-0 h-1 ${
                          isFailed ? 'bg-red-500 animate-pulse' : isDegraded ? 'bg-amber-500' : 'bg-emerald-500'
                        }`}
                      />

                      <div className="flex items-start justify-between">
                        <div>
                          <div className="flex items-center gap-2">
                            <h3 className="font-bold text-base text-white">{svc.name}</h3>
                            <span className="text-xs font-mono bg-gray-800 text-gray-300 px-2 py-0.5 rounded">
                              ID {svc.service_id}
                            </span>
                          </div>
                          <div className="flex items-center gap-2 mt-2">
                            <span
                              className={`text-xs px-2.5 py-0.5 rounded-full font-semibold uppercase tracking-wide ${
                                isFailed
                                  ? 'bg-red-500/20 text-red-400 border border-red-500/40'
                                  : isDegraded
                                  ? 'bg-amber-500/20 text-amber-400 border border-amber-500/40'
                                  : 'bg-emerald-500/20 text-emerald-400 border border-emerald-500/40'
                              }`}
                            >
                              {svc.state}
                            </span>
                            {/* Modular Policy Badges */}
                            {(svc.monitor_mask & 1) > 0 && (
                              <span className="text-[10px] bg-blue-950 text-blue-300 border border-blue-800 px-1.5 py-0.5 rounded">
                                Liveness ({svc.timeout_ms}ms)
                              </span>
                            )}
                            {(svc.monitor_mask & 2) > 0 && (
                              <span className="text-[10px] bg-purple-950 text-purple-300 border border-purple-800 px-1.5 py-0.5 rounded">
                                Threshold (&gt;{svc.metric_threshold})
                              </span>
                            )}
                          </div>
                        </div>
                      </div>

                      {/* Metrics block */}
                      <div className="grid grid-cols-2 gap-2 mt-4 text-xs">
                        <div className="bg-gray-800/50 p-2.5 rounded border border-gray-800">
                          <span className="text-gray-400 block text-[11px]">Heartbeats</span>
                          <span className="font-bold text-white text-sm">{svc.heartbeat_count}</span>
                        </div>
                        <div className="bg-gray-800/50 p-2.5 rounded border border-gray-800">
                          <span className="text-gray-400 block text-[11px]">Incidents</span>
                          <span className="font-bold text-red-400 text-sm">{svc.incident_count}</span>
                        </div>
                        {(svc.monitor_mask & 2) > 0 && (
                          <div className="bg-gray-800/50 p-2.5 rounded border border-gray-800 col-span-2">
                            <div className="flex justify-between items-center">
                              <span className="text-gray-400 text-[11px]">Queue Depth Metric</span>
                              <span
                                className={`font-mono font-bold text-sm ${
                                  svc.last_metric > svc.metric_threshold ? 'text-red-400' : 'text-emerald-400'
                                }`}
                              >
                                {svc.last_metric} / {svc.metric_threshold}
                              </span>
                            </div>
                          </div>
                        )}
                      </div>

                      {/* Interactive Controls */}
                      <div className="flex gap-2 mt-5">
                        <button
                          onClick={() => handleStopHeartbeat(svc.service_id)}
                          disabled={loading || isFailed}
                          className="flex-1 flex items-center justify-center gap-1.5 bg-red-600/20 hover:bg-red-600 text-red-400 hover:text-white border border-red-500/30 px-3 py-2 rounded-lg text-xs font-semibold transition disabled:opacity-40 disabled:cursor-not-allowed"
                        >
                          <Pause className="w-3.5 h-3.5" /> Stop Heartbeat
                        </button>
                        <button
                          onClick={() => handleResumeHeartbeat(svc.service_id)}
                          disabled={loading || isHealthy}
                          className="flex-1 flex items-center justify-center gap-1.5 bg-emerald-600/20 hover:bg-emerald-600 text-emerald-400 hover:text-white border border-emerald-500/30 px-3 py-2 rounded-lg text-xs font-semibold transition disabled:opacity-40 disabled:cursor-not-allowed"
                        >
                          <Play className="w-3.5 h-3.5" /> Resume Heartbeat
                        </button>
                      </div>
                    </div>
                  );
                })}
              </div>
            </div>
          </div>
        )}

        {/* TAB 2: SERVICE MONITORING TABLE */}
        {activeTab === 'services' && (
          <div className="bg-gray-900 border border-gray-800 rounded-xl overflow-hidden shadow">
            <div className="p-4 border-b border-gray-800 flex justify-between items-center">
              <h2 className="font-bold text-white">Registered Services Directory</h2>
              <span className="text-xs text-gray-400">{services.length} services registered in kernel</span>
            </div>
            <div className="overflow-x-auto">
              <table className="w-full text-left text-xs">
                <thead className="bg-gray-800/60 uppercase font-semibold text-gray-400 border-b border-gray-800">
                  <tr>
                    <th className="p-3.5">ID</th>
                    <th className="p-3.5">Service Name</th>
                    <th className="p-3.5">Status</th>
                    <th className="p-3.5">Monitoring Policies</th>
                    <th className="p-3.5">Timeout</th>
                    <th className="p-3.5">Heartbeats</th>
                    <th className="p-3.5">Incidents</th>
                    <th className="p-3.5">Current Metric</th>
                    <th className="p-3.5 text-right">Actions</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-gray-800 font-mono">
                  {services.map((svc) => (
                    <tr key={svc.service_id} className="hover:bg-gray-800/30 transition">
                      <td className="p-3.5 font-bold text-blue-400">#{svc.service_id}</td>
                      <td className="p-3.5 font-sans font-medium text-white">{svc.name}</td>
                      <td className="p-3.5">
                        <span
                          className={`px-2 py-0.5 rounded text-[11px] font-bold ${
                            svc.state === 'HEALTHY'
                              ? 'bg-emerald-500/20 text-emerald-400'
                              : svc.state === 'FAILED'
                              ? 'bg-red-500/20 text-red-400'
                              : 'bg-amber-500/20 text-amber-400'
                          }`}
                        >
                          {svc.state}
                        </span>
                      </td>
                      <td className="p-3.5 font-sans">
                        <span className="text-gray-300">
                          {(svc.monitor_mask & 1 ? 'Heartbeat ' : '') +
                            (svc.monitor_mask & 2 ? 'Threshold ' : '') +
                            (svc.monitor_mask & 4 ? 'Status ' : '')}
                        </span>
                      </td>
                      <td className="p-3.5">{svc.timeout_ms} ms</td>
                      <td className="p-3.5 text-white">{svc.heartbeat_count}</td>
                      <td className="p-3.5 text-red-400 font-bold">{svc.incident_count}</td>
                      <td className="p-3.5">{svc.last_metric}</td>
                      <td className="p-3.5 text-right font-sans space-x-2">
                        <button
                          onClick={() => handleStopHeartbeat(svc.service_id)}
                          className="text-xs bg-red-600/20 hover:bg-red-600 text-red-400 hover:text-white px-2.5 py-1 rounded transition"
                        >
                          Stop
                        </button>
                        <button
                          onClick={() => handleResumeHeartbeat(svc.service_id)}
                          className="text-xs bg-emerald-600/20 hover:bg-emerald-600 text-emerald-400 hover:text-white px-2.5 py-1 rounded transition"
                        >
                          Resume
                        </button>
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>
        )}

        {/* TAB 3: INCIDENT TIMELINE */}
        {activeTab === 'events' && (
          <div className="bg-gray-900 border border-gray-800 rounded-xl overflow-hidden shadow">
            <div className="p-4 border-b border-gray-800 flex justify-between items-center">
              <div>
                <h2 className="font-bold text-white flex items-center gap-2">
                  <ShieldAlert className="w-5 h-5 text-red-400" />
                  Kernel Incident Stream
                </h2>
                <p className="text-xs text-gray-400">Live feed from driver ring buffer (/dev/kernelpulse)</p>
              </div>
              <span className="text-xs bg-blue-950 text-blue-300 border border-blue-800 px-2 py-1 rounded font-mono">
                {events.length} captured events
              </span>
            </div>

            <div className="divide-y divide-gray-800 max-h-[600px] overflow-y-auto font-mono text-xs">
              {events.map((ev) => {
                const isFail = ev.event_type === 'SERVICE_FAILED' || ev.event_type === 'HEARTBEAT_MISSED';
                const isRecover = ev.event_type === 'SERVICE_RECOVERED';
                const isThreshold = ev.event_type === 'METRIC_EXCEEDED';

                return (
                  <div key={ev.event_id} className="p-4 hover:bg-gray-800/40 transition flex items-center justify-between">
                    <div className="flex items-center space-x-4">
                      <span className="text-gray-500 w-12">#{ev.event_id}</span>
                      <span
                        className={`px-2.5 py-1 rounded text-[11px] font-bold ${
                          isFail
                            ? 'bg-red-500/20 text-red-400 border border-red-500/30'
                            : isRecover
                            ? 'bg-emerald-500/20 text-emerald-400 border border-emerald-500/30'
                            : isThreshold
                            ? 'bg-amber-500/20 text-amber-400 border border-amber-500/30'
                            : 'bg-blue-500/20 text-blue-400 border border-blue-500/30'
                        }`}
                      >
                        {ev.event_type}
                      </span>
                      <span className="font-sans font-medium text-white">{ev.description}</span>
                    </div>

                    <div className="text-right text-gray-400">
                      <div>Service #{ev.service_id}</div>
                      <div className="text-[10px] text-gray-500">
                        {new Date(ev.timestamp_ms).toLocaleTimeString()}
                      </div>
                    </div>
                  </div>
                );
              })}
              <div ref={eventsEndRef} />
            </div>
          </div>
        )}

        {/* TAB 4: ANALYTICS & BUFFER */}
        {activeTab === 'analytics' && (
          <div className="grid grid-cols-1 md:grid-cols-2 gap-6">
            <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow">
              <h2 className="font-bold text-white text-base mb-4 flex items-center gap-2">
                <Cpu className="w-5 h-5 text-blue-400" />
                Kernel Ring Buffer Telemetry
              </h2>
              {bufferInfo && (
                <div className="space-y-4">
                  <div>
                    <div className="flex justify-between text-xs mb-1">
                      <span className="text-gray-400">Buffer Utilization</span>
                      <span className="font-mono text-white font-bold">
                        {bufferInfo.count} / {bufferInfo.capacity} events (
                        {Math.round((bufferInfo.count / bufferInfo.capacity) * 100)}%)
                      </span>
                    </div>
                    <div className="w-full bg-gray-800 h-3 rounded-full overflow-hidden">
                      <div
                        className="bg-blue-500 h-full transition-all"
                        style={{ width: `${(bufferInfo.count / bufferInfo.capacity) * 100}%` }}
                      />
                    </div>
                  </div>

                  <div className="grid grid-cols-2 gap-3 text-xs font-mono">
                    <div className="bg-gray-800/50 p-3 rounded border border-gray-800">
                      <span className="text-gray-400 block">Head Pointer</span>
                      <span className="text-lg font-bold text-white">{bufferInfo.head}</span>
                    </div>
                    <div className="bg-gray-800/50 p-3 rounded border border-gray-800">
                      <span className="text-gray-400 block">Tail Pointer</span>
                      <span className="text-lg font-bold text-white">{bufferInfo.tail}</span>
                    </div>
                    <div className="bg-gray-800/50 p-3 rounded border border-gray-800 col-span-2">
                      <span className="text-gray-400 block">Overflow Counter</span>
                      <span
                        className={`text-lg font-bold ${
                          bufferInfo.overflow_count > 0 ? 'text-red-400' : 'text-emerald-400'
                        }`}
                      >
                        {bufferInfo.overflow_count} dropped/overwritten events
                      </span>
                    </div>
                  </div>
                </div>
              )}
            </div>

            <div className="bg-gray-900 border border-gray-800 rounded-xl p-5 shadow">
              <h2 className="font-bold text-white text-base mb-4 flex items-center gap-2">
                <Database className="w-5 h-5 text-emerald-400" />
                Driver Aggregate Statistics
              </h2>
              {stats && (
                <div className="space-y-3 text-xs font-mono">
                  <div className="flex justify-between p-2.5 bg-gray-800/40 rounded">
                    <span className="text-gray-400 font-sans">Total Emitted Events:</span>
                    <span className="font-bold text-white">{stats.total_events_emitted}</span>
                  </div>
                  <div className="flex justify-between p-2.5 bg-gray-800/40 rounded">
                    <span className="text-gray-400 font-sans">Total Heartbeats Counted:</span>
                    <span className="font-bold text-emerald-400">{stats.total_heartbeats}</span>
                  </div>
                  <div className="flex justify-between p-2.5 bg-gray-800/40 rounded">
                    <span className="text-gray-400 font-sans">Total Kernel Incidents:</span>
                    <span className="font-bold text-red-400">{stats.total_incidents}</span>
                  </div>
                  <div className="flex justify-between p-2.5 bg-gray-800/40 rounded">
                    <span className="text-gray-400 font-sans">Degraded Incidents:</span>
                    <span className="font-bold text-amber-400">{stats.degraded_services}</span>
                  </div>
                </div>
              )}
            </div>
          </div>
        )}
      </div>

      {/* Register Service Modal */}
      {showModal && (
        <div className="fixed inset-0 bg-black/70 backdrop-blur-sm flex items-center justify-center p-4 z-50">
          <div className="bg-gray-900 border border-gray-800 rounded-xl max-w-md w-full p-6 shadow-2xl space-y-4">
            <h3 className="text-lg font-bold text-white">Register Monitored Service</h3>
            <p className="text-xs text-gray-400">
              Allocates a new service slot in the Linux kernel registry table via IOCTL.
            </p>

            <form onSubmit={handleRegisterService} className="space-y-4 text-xs">
              <div>
                <label className="block text-gray-300 font-medium mb-1">Service Name</label>
                <input
                  type="text"
                  required
                  placeholder="e.g. Cache Worker"
                  value={newServiceName}
                  onChange={(e) => setNewServiceName(e.target.value)}
                  className="w-full bg-gray-800 border border-gray-700 rounded-lg px-3 py-2 text-white focus:outline-none focus:border-blue-500"
                />
              </div>

              <div>
                <label className="block text-gray-300 font-medium mb-1">Heartbeat Timeout (ms)</label>
                <input
                  type="number"
                  min="200"
                  step="100"
                  value={newServiceTimeout}
                  onChange={(e) => setNewServiceTimeout(e.target.value)}
                  className="w-full bg-gray-800 border border-gray-700 rounded-lg px-3 py-2 text-white focus:outline-none focus:border-blue-500"
                />
              </div>

              <div className="pt-2 border-t border-gray-800 space-y-2">
                <label className="flex items-center gap-2 text-gray-300 cursor-pointer">
                  <input
                    type="checkbox"
                    checked={enableThresholdCheck}
                    onChange={(e) => setEnableThresholdCheck(e.target.checked)}
                    className="rounded bg-gray-800 border-gray-700 text-blue-600 focus:ring-0"
                  />
                  <span>Enable Metric Threshold Policy (KP_MON_METRIC_THRESHOLD)</span>
                </label>

                {enableThresholdCheck && (
                  <div>
                    <label className="block text-gray-400 mb-1">Alert Threshold Value</label>
                    <input
                      type="number"
                      min="1"
                      value={newServiceMetricThreshold}
                      onChange={(e) => setNewServiceMetricThreshold(e.target.value)}
                      className="w-full bg-gray-800 border border-gray-700 rounded-lg px-3 py-2 text-white focus:outline-none focus:border-blue-500"
                    />
                  </div>
                )}
              </div>

              <div className="flex justify-end space-x-3 pt-4 border-t border-gray-800">
                <button
                  type="button"
                  onClick={() => setShowModal(false)}
                  className="px-4 py-2 bg-gray-800 hover:bg-gray-700 text-gray-300 rounded-lg transition"
                >
                  Cancel
                </button>
                <button
                  type="submit"
                  className="px-4 py-2 bg-blue-600 hover:bg-blue-500 text-white font-semibold rounded-lg shadow transition"
                >
                  Register
                </button>
              </div>
            </form>
          </div>
        </div>
      )}
    </div>
  );
}
