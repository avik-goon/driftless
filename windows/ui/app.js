(function () {
  "use strict";

  const isWebView2 = Boolean(window.chrome && window.chrome.webview);

  const MOODS = {
    sleeping:   { accent: "#A69BFF", glow: "rgba(139,123,255,0.22)", glow2: "rgba(196,188,255,0.16)", line: "Paused — Windows speakers restored" },
    waiting:    { accent: "#38BDF8", glow: "rgba(56,189,248,0.32)",  glow2: "rgba(139,123,255,0.22)", line: "Scanning LAN :48501 for your phone…" },
    vibing:     { accent: "#34D399", glow: "rgba(52,211,153,0.36)",  glow2: "rgba(196,188,255,0.28)", line: "Zero-drift stereo locked" },
    congestion: { accent: "#FBBF24", glow: "rgba(251,191,36,0.34)",  glow2: "rgba(196,188,255,0.22)", line: "Bumpy Wi-Fi — In-Band FEC shielding audio" },
    poor:       { accent: "#FB7185", glow: "rgba(251,113,133,0.38)", glow2: "rgba(251,191,36,0.18)",  line: "Drop-Over-Delay active — shedding late frames" },
  };

  const state = {
    running: true,
    connected: false,
    mood: "waiting",
    mutePc: true,
    micEnabled: true,
    vbCable: false,
    privateMode: false,
    fecAllowed: true,
    startup: false,
    baseBitrateKbps: 192,
    micGainPct: 100,
    energyPct: 0,
    sfx: false,
    session: {
      hostname: "WINDOWS-PC",
      lan_ip: "127.0.0.1",
      tailscale_ip: "",
      port: 48500,
      token: "",
      uri: "",
    },
    lateDrops: 0,
  };

  // --- Optional soft chime ---
  let actx = null;
  function chime(freq = 520, dur = 0.08) {
    if (!state.sfx) return;
    try {
      actx = actx || new (window.AudioContext || window.webkitAudioContext)();
      const o = actx.createOscillator(), g = actx.createGain();
      o.type = "sine";
      o.frequency.setValueAtTime(freq, actx.currentTime);
      o.frequency.exponentialRampToValueAtTime(freq * 1.24, actx.currentTime + dur);
      g.gain.setValueAtTime(0.05, actx.currentTime);
      g.gain.exponentialRampToValueAtTime(0.001, actx.currentTime + dur);
      o.connect(g); g.connect(actx.destination); o.start(); o.stop(actx.currentTime + dur);
    } catch (_) {}
  }

  function toast(msg) {
    const el = document.createElement("div");
    el.className = "toast";
    el.textContent = msg;
    document.getElementById("toastWrap").appendChild(el);
    setTimeout(() => { el.style.opacity = "0"; el.style.transition = "opacity .25s"; setTimeout(() => el.remove(), 260); }, 2400);
  }

  function copy(text, label) {
    if (!text || text === "—") return;
    navigator.clipboard?.writeText(text).catch(() => {});
    chime(660, 0.08);
    toast(label || "Copied to clipboard");
  }

  function sendNative(obj) {
    if (isWebView2) {
      window.chrome.webview.postMessage(JSON.stringify(obj));
    }
  }

  function setMoodVisual(m, customWhisper) {
    state.mood = m;
    const cfg = MOODS[m] || MOODS.waiting;
    const root = document.documentElement.style;
    root.setProperty("--mood-accent", cfg.accent);
    root.setProperty("--mood-glow", cfg.glow);
    root.setProperty("--mood-glow-2", cfg.glow2);
    document.getElementById("heroCanvas").setAttribute("data-mood", m);
    document.getElementById("ledL").setAttribute("fill", cfg.accent);
    document.getElementById("ledR").setAttribute("fill", cfg.accent);
    document.getElementById("whisperText").textContent = customWhisper || cfg.line;
    document.querySelectorAll(".dock-pill.mood").forEach((b) => b.classList.toggle("active", b.dataset.mood === m));
    document.getElementById("boomMic").classList.toggle("on", state.micEnabled && state.vbCable && m !== "sleeping");
  }

  function updateEnergy(pct) {
    state.energyPct = pct;
    const hc = document.getElementById("heroCanvas");
    const norm = Math.max(0.15, Math.min(1, pct / 100));
    hc.style.setProperty("--beat-dur", (0.88 - norm * 0.44).toFixed(2) + "s");
    hc.style.setProperty("--bounce", (0.28 + norm * 1.15).toFixed(2));
  }

  function syncButtons() {
    const p = document.getElementById("dockPower");
    p.className = state.running ? "dock-cta stop" : "dock-cta";
    p.textContent = state.running ? "■ Stop" : "▶ Start";

    document.getElementById("dockMute").classList.toggle("on", state.mutePc);
    document.getElementById("dockMute").textContent = state.mutePc ? "🔇 Muted" : "🔊 Dual";
    document.getElementById("swMute").classList.toggle("on", state.mutePc);
    document.getElementById("outChip").textContent = state.mutePc ? "Phone Only" : "PC + Phone";

    const micActive = state.micEnabled && state.vbCable;
    document.getElementById("dockMic").classList.toggle("on", micActive);
    document.getElementById("swMic").classList.toggle("on", micActive);
    document.getElementById("swFec").classList.toggle("on", state.fecAllowed);
    document.getElementById("swStartup").classList.toggle("on", state.startup);
    document.getElementById("btnPrivate").textContent = state.privateMode ? "Private: On" : "Private: Off";
    document.getElementById("btnPrivate").classList.toggle("on", state.privateMode);

    const vb = document.getElementById("vbChip");
    if (state.vbCable) {
      vb.className = "ghost-pill on"; vb.textContent = "VB-Cable Ready";
      document.getElementById("fcMic").textContent = state.micEnabled ? "Ready" : "Muted";
      document.getElementById("fcMicSub").textContent = "VB-Cable • A2DP";
    } else {
      vb.className = "ghost-pill warn"; vb.textContent = "VB-Cable Missing";
      document.getElementById("fcMic").textContent = "No Cable";
      document.getElementById("fcMicSub").textContent = "Optional install";
    }
    document.getElementById("boomMic").classList.toggle("on", micActive && state.mood !== "sleeping");
  }

  function renderPairing() {
    document.getElementById("kvHost").textContent = state.session.hostname || "—";
    document.getElementById("kvLan").textContent = state.session.lan_ip ? `${state.session.lan_ip}:${state.session.port}` : "—";
    document.getElementById("kvTs").textContent = state.session.tailscale_ip ? `${state.session.tailscale_ip}:${state.session.port}` : "Not detected";
    document.getElementById("kvTok").textContent = state.session.token || "—";
    const uri = state.session.uri;
    const svg = document.getElementById("qrSvg");
    if (uri && window.DriftlessQR) {
      try { window.DriftlessQR.renderQrSvg(svg, uri, "#141026", 3); } catch (e) { console.error(e); }
    }
  }

  function logEvent(obj, color) {
    const log = document.getElementById("jsonLog");
    const div = document.createElement("div");
    div.style.color = color || "#C4BCFF";
    div.textContent = JSON.stringify(obj);
    log.appendChild(div);
    while (log.children.length > 40) log.removeChild(log.firstChild);
    log.scrollTop = log.scrollHeight;
  }

  function populateDevices(endpoints) {
    const capSel = document.getElementById("captureSelect");
    const micSel = document.getElementById("micSelect");
    capSel.innerHTML = "";
    micSel.innerHTML = "";

    const defOpt = document.createElement("option");
    defOpt.value = ""; defOpt.textContent = "Default Render Device (Auto)";
    capSel.appendChild(defOpt);

    let foundVb = false;
    for (const ep of endpoints || []) {
      const o = document.createElement("option");
      o.value = ep.id; o.textContent = ep.is_default ? `${ep.name} (Default)` : ep.name;
      capSel.appendChild(o);
      if (ep.is_vb_cable) {
        foundVb = true;
        const mo = document.createElement("option");
        mo.value = ep.id; mo.textContent = ep.name;
        micSel.appendChild(mo);
      }
    }
    if (!foundVb) {
      const mo = document.createElement("option");
      mo.value = ""; mo.textContent = "VB-Audio Virtual Cable not detected";
      micSel.appendChild(mo);
    }
    state.vbCable = foundVb;
    syncButtons();
  }

  function handleEngineEvent(ev) {
    if (!ev || !ev.event) return;
    if (ev.event === "started") {
      state.running = true;
      state.session = {
        hostname: ev.hostname || "WINDOWS-PC",
        lan_ip: ev.lan_ip || "",
        tailscale_ip: ev.tailscale_ip || "",
        port: ev.port || 48500,
        token: ev.token || "",
        uri: ev.uri || "",
      };
      state.vbCable = Boolean(ev.vb_cable);
      state.mutePc = Boolean(ev.virtual_sink);
      renderPairing();
      syncButtons();
      setMoodVisual("waiting", `Ready on ${ev.lan_ip}:${ev.port}`);
      logEvent(ev, "#38BDF8");
    } else if (ev.event === "telemetry") {
      state.connected = Boolean(ev.connected);
      state.lateDrops = ev.late_drops || 0;
      if (typeof ev.vb_cable === "boolean") state.vbCable = ev.vb_cable;
      if (typeof ev.muted_pc === "boolean") state.mutePc = ev.muted_pc;
      updateEnergy(ev.connected ? Math.max(15, ev.energy_pct || 0) : 0);

      document.getElementById("fcRtt").textContent = ev.connected ? `${Number(ev.rtt_ms).toFixed(1)} ms` : "—";
      document.getElementById("fcJit").textContent = ev.connected ? `${Number(ev.jitter_ms).toFixed(1)} ms` : "—";
      document.getElementById("fcLoss").textContent = `${Number(ev.loss_pct).toFixed(1)}% loss`;
      document.getElementById("fcBr").textContent = `${ev.bitrate_kbps} kbps`;
      document.getElementById("fcFec").textContent = `48 kHz • FEC ${ev.fec ? "On" : "Off"}`;
      document.getElementById("routePill").textContent = ev.tailscale ? "Tailscale" : "LAN";
      document.getElementById("fcRoute").textContent = ev.tailscale ? "Tailscale MTU Safe" : (ev.client_ip || "LAN Direct");
      document.getElementById("dropsBadge").textContent = `${state.lateDrops} late drops`;
      if (state.vbCable) {
        document.getElementById("fcMic").textContent = ev.mic_rx ? "RX Active" : (state.micEnabled ? "Ready" : "Muted");
      }

      if (!state.running) setMoodVisual("sleeping");
      else if (!ev.connected) setMoodVisual("waiting");
      else if (ev.poor_signal) setMoodVisual("poor");
      else if (ev.fec) setMoodVisual("congestion");
      else setMoodVisual("vibing", `Zero-drift groove • ${Math.round(ev.rtt_ms)} ms`);

      syncButtons();
      logEvent(ev, MOODS[state.mood].accent);
    } else if (ev.event === "devices") {
      populateDevices(ev.endpoints);
    } else if (ev.event === "stopped") {
      state.running = false;
      state.connected = false;
      updateEnergy(0);
      setMoodVisual("sleeping");
      syncButtons();
    } else if (ev.event === "startup") {
      state.startup = Boolean(ev.enabled);
      syncButtons();
    } else if (ev.event === "error") {
      toast(ev.message || "Engine error");
      logEvent(ev, "#FB7185");
    }
  }

  // --- Wire WebView2 bridge ---
  if (isWebView2) {
    window.chrome.webview.addEventListener("message", (event) => {
      try {
        const data = typeof event.data === "string" ? JSON.parse(event.data) : event.data;
        handleEngineEvent(data);
      } catch (e) { console.error(e); }
    });
    document.getElementById("modeSubtitle").textContent = "Windows Studio • WASAPI Live";
    sendNative({ cmd: "init" });
  } else {
    // Graceful browser preview mode
    document.getElementById("modeSubtitle").textContent = "Browser Preview • Demo Mode";
    document.getElementById("demoStrip").classList.add("show");
    state.vbCable = true;
    state.session = {
      hostname: "DESKTOP-DRIFT",
      lan_ip: "192.168.1.15",
      tailscale_ip: "100.84.19.12",
      port: 48500,
      token: "a9f3c2017b4e8d55",
      uri: "driftless://192.168.1.15:48500?token=a9f3c2017b4e8d55&name=DESKTOP-DRIFT&ts=100.84.19.12",
    };
    populateDevices([
      { id: "dev1", name: "Speakers (Realtek Audio)", is_default: true, is_vb_cable: false },
      { id: "vb1", name: "CABLE Input (VB-Audio Virtual Cable)", is_default: false, is_vb_cable: true },
    ]);
    renderPairing();
    setMoodVisual("vibing", "Preview mode — zero-drift groove!");
    updateEnergy(70);
  }

  // --- UI Event Bindings ---
  document.querySelectorAll(".nav-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      chime(500, 0.06);
      const id = btn.dataset.tab;
      document.querySelectorAll(".nav-btn").forEach((b) => b.classList.toggle("active", b === btn));
      document.querySelectorAll(".view").forEach((v) => v.classList.toggle("active", v.id === "view-" + id));
    });
  });

  document.getElementById("dockQrBtn").addEventListener("click", () => {
    document.querySelector('.nav-btn[data-tab="pair"]').click();
  });

  document.getElementById("dockPower").addEventListener("click", () => {
    state.running = !state.running;
    sendNative({ cmd: state.running ? "start" : "stop" });
    setMoodVisual(state.running ? "waiting" : "sleeping");
    syncButtons();
    chime(state.running ? 580 : 340, 0.09);
  });

  function onToggleMute() {
    state.mutePc = !state.mutePc;
    sendNative({ cmd: "mute", value: state.mutePc });
    syncButtons();
    chime(state.mutePc ? 380 : 540, 0.07);
  }
  document.getElementById("dockMute").addEventListener("click", onToggleMute);
  document.getElementById("swMute").addEventListener("click", onToggleMute);

  function onToggleMic() {
    if (!state.vbCable && !state.micEnabled) {
      toast("Install VB-Audio Virtual Cable to use Phone Mic on Windows");
      return;
    }
    state.micEnabled = !state.micEnabled;
    sendNative({ cmd: "mic", value: state.micEnabled });
    syncButtons();
    chime(state.micEnabled ? 640 : 320, 0.07);
  }
  document.getElementById("dockMic").addEventListener("click", onToggleMic);
  document.getElementById("swMic").addEventListener("click", onToggleMic);

  document.getElementById("swFec").addEventListener("click", () => {
    state.fecAllowed = !state.fecAllowed;
    sendNative({ cmd: "set-fec", value: state.fecAllowed });
    syncButtons();
  });

  document.getElementById("swStartup").addEventListener("click", () => {
    state.startup = !state.startup;
    sendNative({ cmd: "set-startup", value: state.startup });
    syncButtons();
  });

  document.getElementById("brSlider").addEventListener("input", (e) => {
    state.baseBitrateKbps = Number(e.target.value);
    document.getElementById("brLabel").textContent = `${state.baseBitrateKbps}k`;
  });
  document.getElementById("brSlider").addEventListener("change", (e) => {
    sendNative({ cmd: "set-bitrate", value: Number(e.target.value) * 1000 });
  });

  document.getElementById("gainSlider").addEventListener("input", (e) => {
    state.micGainPct = Number(e.target.value);
    document.getElementById("gainLbl").textContent = `${state.micGainPct}%`;
    sendNative({ cmd: "gain", value: state.micGainPct });
  });

  document.getElementById("captureSelect").addEventListener("change", (e) => {
    sendNative({ cmd: "set-device", value: e.target.value });
  });
  document.getElementById("micSelect").addEventListener("change", (e) => {
    sendNative({ cmd: "set-mic-device", value: e.target.value });
  });

  document.getElementById("btnPrivate").addEventListener("click", () => {
    state.privateMode = !state.privateMode;
    sendNative({ cmd: "set-private", value: state.privateMode });
    syncButtons();
  });
  document.getElementById("btnRotate").addEventListener("click", () => {
    sendNative({ cmd: "rotate-token" });
    toast("Rotating pairing token…");
  });
  document.getElementById("btnFwCopy").addEventListener("click", () => {
    copy('netsh advfirewall firewall add rule name="Driftless Audio UDP" dir=in action=allow protocol=UDP localport=48500,48501', "Copied Firewall command");
  });

  document.querySelectorAll("[data-copy]").forEach((btn) => {
    btn.addEventListener("click", () => copy(document.getElementById(btn.dataset.copy).textContent));
  });

  document.getElementById("sfxPill").addEventListener("click", (e) => {
    state.sfx = !state.sfx;
    e.currentTarget.classList.toggle("on", state.sfx);
    e.currentTarget.textContent = state.sfx ? "SFX On" : "SFX Off";
    if (state.sfx) chime(620, 0.1);
  });

  document.getElementById("btnMin").addEventListener("click", () => sendNative({ cmd: "minimize" }));
  document.getElementById("btnClose").addEventListener("click", () => sendNative({ cmd: "hide" }));

  document.querySelectorAll(".dock-pill.mood").forEach((btn) => {
    btn.addEventListener("click", () => setMoodVisual(btn.dataset.mood));
  });

  // Titlebar drag fallback for Win32
  document.getElementById("dragBar").addEventListener("mousedown", (e) => {
    if (isWebView2 && e.button === 0 && !e.target.closest("button, nav")) {
      sendNative({ cmd: "drag" });
    }
  });

  // Interactive monkey boop & eye tracking
  document.getElementById("monkeyStage").addEventListener("click", () => {
    const el = document.getElementById("monkeyStage");
    el.classList.remove("boop"); void el.offsetWidth; el.classList.add("boop");
    chime(700, 0.1);
    ["♪", "♫", "✦"].forEach((sym, i) => setTimeout(() => spawnFx(sym, i % 2 ? "#C4BCFF" : "#34D399"), i * 90));
  });

  document.addEventListener("mousemove", (e) => {
    if (state.mood === "sleeping" || state.mood === "poor" || state.mood === "vibing") return;
    const r = document.getElementById("monkeyStage")?.getBoundingClientRect();
    if (!r) return;
    const dx = Math.max(-4.5, Math.min(4.5, (e.clientX - (r.left + r.width / 2)) / 70));
    const dy = Math.max(-3.5, Math.min(3.5, (e.clientY - (r.top + r.height / 2)) / 70));
    document.getElementById("pupilL").setAttribute("transform", `translate(${dx.toFixed(1)}, ${dy.toFixed(1)})`);
    document.getElementById("pupilR").setAttribute("transform", `translate(${dx.toFixed(1)}, ${dy.toFixed(1)})`);
  });

  function spawnFx(sym, color) {
    const layer = document.getElementById("fxLayer");
    const el = document.createElement("span");
    el.className = "fx-orb"; el.textContent = sym; el.style.color = color;
    el.style.left = (Math.random() < 0.5 ? 28 + Math.random() * 10 : 62 + Math.random() * 10) + "%";
    el.style.top = (36 + Math.random() * 18) + "%";
    el.style.setProperty("--dx1", (Math.random() * 20 - 10) + "px");
    el.style.setProperty("--dx2", (Math.random() * 54 - 27) + "px");
    layer.appendChild(el);
    setTimeout(() => el.remove(), 2150);
  }

  setInterval(() => {
    if (state.mood === "vibing") spawnFx(Math.random() < 0.5 ? "♪" : "♫", Math.random() < 0.5 ? "#34D399" : "#C4BCFF");
    else if (state.mood === "sleeping") spawnFx("z", "rgba(196,188,255,0.75)");
    else if (state.mood === "waiting") spawnFx("◦", "#38BDF8");
    else if (state.mood === "poor") spawnFx("!", "#FB7185");
  }, 1100);

  // Live packet ribbon animation
  const pkts = [];
  let acc = 0;
  function drawStream() {
    const c = document.getElementById("streamCanvas");
    if (c) {
      const ctx = c.getContext("2d"), w = c.width, h = c.height;
      ctx.clearRect(0, 0, w, h);
      const lg = ctx.createLinearGradient(0, 0, w, 0);
      lg.addColorStop(0, "rgba(196,188,255,0)");
      lg.addColorStop(0.5, "rgba(255,255,255,0.16)");
      lg.addColorStop(1, "rgba(52,211,153,0)");
      ctx.strokeStyle = lg; ctx.lineWidth = 1.5;
      ctx.beginPath(); ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2); ctx.stroke();

      if (state.mood !== "sleeping") {
        acc++;
        const gap = state.mood === "waiting" ? 34 : 11;
        if (acc >= gap) {
          acc = 0;
          const drop = (state.mood === "poor" && Math.random() < 0.34) || (state.mood === "congestion" && Math.random() < 0.1);
          pkts.push({ x: -8, y: h / 2, vy: 0, dropAt: drop ? w * (0.35 + Math.random() * 0.32) : 9999, color: (MOODS[state.mood] || MOODS.waiting).accent, len: state.mood === "waiting" ? 6 : 16 });
        }
      }
      for (let i = pkts.length - 1; i >= 0; i--) {
        const p = pkts[i];
        p.x += state.mood === "poor" ? 2.4 + Math.random() * 1.5 : 3.5;
        if (p.x >= p.dropAt) { p.vy += 0.32; p.y += p.vy; }
        const fade = Math.min(1, p.x / 36, (w - p.x) / 36);
        ctx.globalAlpha = Math.max(0, fade * (1 - (p.y - h / 2) / 18));
        ctx.fillStyle = p.color; ctx.shadowColor = p.color; ctx.shadowBlur = 10;
        ctx.beginPath(); ctx.roundRect(p.x, p.y - 2.5, p.len, 5, 3); ctx.fill();
        ctx.shadowBlur = 0; ctx.globalAlpha = 1;
        if (p.x > w + 16 || p.y > h + 14) pkts.splice(i, 1);
      }
    }
    requestAnimationFrame(drawStream);
  }
  requestAnimationFrame(drawStream);
})();
