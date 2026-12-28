/* ==========================================================================
   starlight — Central-Axis WebGL2 Metaball/Ripple Engine + Verlet LFOs + Audio
   ========================================================================== */

(function () {
  "use strict";

  const dict = window.STARLIGHT_I18N || {};
  const prefersReducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)").matches;

  // --------------------------------------------------------------------------
  // 1. Language & Theme State
  // --------------------------------------------------------------------------
  function detectInitialLang() {
    const params = new URLSearchParams(window.location.search);
    const q = params.get("lang");
    if (q === "zh" || q === "en") return q;
    try {
      const saved = localStorage.getItem("starlight_lang");
      if (saved === "zh" || saved === "en") return saved;
    } catch (_) {}
    const navLang = (navigator.language || "en").toLowerCase();
    return navLang.startsWith("zh") ? "zh" : "en";
  }

  let currentLang = detectInitialLang();
  let currentTheme = "light";
  try {
    const savedTheme = localStorage.getItem("starlight_theme");
    if (savedTheme === "dark" || savedTheme === "light") currentTheme = savedTheme;
  } catch (_) {}

  function t(key) {
    const table = dict[currentLang] || dict.en || {};
    return table[key] !== undefined ? table[key] : key;
  }

  const themeBtn = document.getElementById("themeToggle");
  function updateThemeLabel() {
    if (!themeBtn) return;
    const label = currentTheme === "light" ? t("themeDark") : t("themeLight");
    themeBtn.setAttribute("aria-label", label);
    themeBtn.setAttribute("title", label);
    themeBtn.setAttribute("aria-pressed", String(currentTheme === "dark"));
  }

  function applyTheme(theme) {
    currentTheme = theme;
    document.documentElement.setAttribute("data-theme", theme);
    updateThemeLabel();
    try {
      localStorage.setItem("starlight_theme", theme);
    } catch (_) {}
  }

  // UI Showcase Gallery state
  const uiMap = {
    canvas: { src: "assets/images/ui-canvas.png", capKey: "capCanvas" },
    source: { src: "assets/images/ui-source-inspector.png", capKey: "capSource" },
    relay: { src: "assets/images/ui-relay-inspector.png", capKey: "capRelay" },
    lfo: { src: "assets/images/ui-lfo-inspector.png", capKey: "capLfo" },
    timeline: { src: "assets/images/ui-precision-mode.png", capKey: "capTimeline" },
    mix: { src: "assets/images/ui-zh-custom-mix.png", capKey: "capMix" }
  };
  let activeUiKey = "canvas";
  const uiImg = document.getElementById("uiShowcaseImg");
  const uiCap = document.getElementById("uiShowcaseCaption");

  function setUiShowcase(key, animateSwap) {
    const item = uiMap[key] || uiMap.canvas;
    const changed = key !== activeUiKey;
    activeUiKey = key;
    if (uiCap) uiCap.textContent = t(item.capKey);
    if (!uiImg) return;
    if (animateSwap && changed && !prefersReducedMotion) {
      uiImg.classList.add("is-swapping");
      setTimeout(() => {
        uiImg.src = item.src;
        requestAnimationFrame(() => uiImg.classList.remove("is-swapping"));
      }, 150);
    } else {
      uiImg.src = item.src;
    }
  }

  document.querySelectorAll(".ui-tabs .flat-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      const tabsSeg = btn.closest(".flat-seg");
      document.querySelectorAll(".ui-tabs .flat-btn").forEach((b) => {
        const active = b === btn;
        b.classList.toggle("is-active", active);
        b.setAttribute("aria-selected", String(active));
      });
      setUiShowcase(btn.dataset.ui || "canvas", true);
      if (tabsSeg) syncGlider(tabsSeg, true);
    });
  });

  function applyLanguage(lang, animateLangGlider) {
    currentLang = lang;
    document.documentElement.lang = lang === "zh" ? "zh-CN" : "en";
    document.title = t("pageTitle");

    document.querySelectorAll("[data-i18n]").forEach((el) => {
      if (el.id === "themeToggle" || el.id === "uiShowcaseCaption") return;
      el.textContent = t(el.getAttribute("data-i18n"));
    });

    updateThemeLabel();
    setUiShowcase(activeUiKey);

    document.querySelectorAll("[data-lang-opt]").forEach((el) => {
      const active = el.getAttribute("data-lang-opt") === lang;
      el.classList.toggle("is-active", active);
      el.setAttribute("aria-pressed", String(active));
    });

    try {
      localStorage.setItem("starlight_lang", lang);
    } catch (_) {}

    if (organism) {
      organism.refreshLabels();
    }
    requestAnimationFrame(() => {
      const langSeg = document.getElementById("langSeg");
      segGroups.forEach((seg) => syncGlider(seg, Boolean(animateLangGlider && seg === langSeg)));
      syncNavSeed();
    });
  }

  // --------------------------------------------------------------------------
  // 1a. Living OKLab Ceramic Grain WebGL2 Background (04 · Plugin UI Palette)
  // --------------------------------------------------------------------------
  (function initCeramicGrainBg() {
    const canvas = document.getElementById("ceramicGrainBg");
    if (!canvas) return;
    const gl = canvas.getContext("webgl2", { antialias: false, alpha: false, depth: false });
    if (!gl) return;

    const vsSrc = `#version 300 es
      in vec2 a_pos;
      out vec2 v_uv;
      void main() {
        v_uv = a_pos * 0.5 + 0.5;
        gl_Position = vec4(a_pos, 0.0, 1.0);
      }
    `;

    // True OKLab Mesh (5 drifting points) + Static 1.5px Color-Index Scatter Grain
    const fsSrc = `#version 300 es
      precision highp float;
      in vec2 v_uv;
      out vec4 outColor;

      uniform vec2 u_res;
      uniform float u_dpr;
      uniform float u_time;
      uniform float u_scroll;
      uniform float u_dark;
      uniform vec3 u_lightCols[6];
      uniform vec3 u_darkCols[6];

      vec3 srgbToLinear(vec3 c) {
        return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
      }
      vec3 linearToSrgb(vec3 c) {
        c = clamp(c, 0.0, 1.0);
        return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
      }
      vec3 linearToOklab(vec3 c) {
        float l = 0.4122214708 * c.r + 0.5363325363 * c.g + 0.0514459929 * c.b;
        float m = 0.2119034982 * c.r + 0.6806995451 * c.g + 0.1073969566 * c.b;
        float s = 0.0883024619 * c.r + 0.2817188376 * c.g + 0.6299787005 * c.b;
        float l_ = pow(max(l, 0.0), 1.0 / 3.0);
        float m_ = pow(max(m, 0.0), 1.0 / 3.0);
        float s_ = pow(max(s, 0.0), 1.0 / 3.0);
        return vec3(
          0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
          1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
          0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_
        );
      }
      vec3 oklabToLinear(vec3 lab) {
        float l_ = lab.x + 0.3963377774 * lab.y + 0.2158037573 * lab.z;
        float m_ = lab.x - 0.1055613458 * lab.y - 0.0638541728 * lab.z;
        float s_ = lab.x - 0.0894841775 * lab.y - 1.2914855480 * lab.z;
        float l = l_ * l_ * l_;
        float m = m_ * m_ * m_;
        float s = s_ * s_ * s_;
        return vec3(
          +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
          -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
          -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s
        );
      }

      vec3 sampleOklab(float t, vec3 cols[6]) {
        float x = clamp(t, 0.0, 1.0) * 5.0;
        int idx = clamp(int(floor(x)), 0, 4);
        float f = x >= 5.0 ? 1.0 : fract(x);
        vec3 a = linearToOklab(srgbToLinear(cols[idx]));
        vec3 b = linearToOklab(srgbToLinear(cols[idx + 1]));
        return linearToSrgb(oklabToLinear(mix(a, b, f)));
      }

      float hash21(vec2 p) {
        p = fract(p * vec2(123.34, 456.21));
        p += dot(p, p + 45.32);
        return fract(p.x * p.y);
      }

      // 5 drifting soft mesh points (12-16s organic orbit + scroll drift)
      float shapeCeramicMesh(vec2 uv, float tm, float scr) {
        vec2 pts[5];
        float vals[5];
        // Anchor 0: quiet ceramic/dark center-top behind hero & central text
        pts[0] = vec2(0.48 + 0.08 * sin(tm * 0.38), 0.56 + 0.07 * cos(tm * 0.31)); vals[0] = 0.03;
        // Anchor 1: soft sage mist gliding upper-left
        pts[1] = vec2(0.14 + 0.14 * cos(tm * 0.44 + scr * 1.4), 0.76 + 0.12 * sin(tm * 0.36)); vals[1] = 0.36;
        // Anchor 2: warm amber pool gliding upper-right
        pts[2] = vec2(0.86 + 0.12 * sin(tm * 0.41 - scr * 1.2), 0.78 + 0.13 * cos(tm * 0.33)); vals[2] = 0.66;
        // Anchor 3: soft violet / moss-highlight drifting lower-right
        pts[3] = vec2(0.84 + 0.13 * cos(tm * 0.35 + scr * 1.6), 0.20 + 0.12 * sin(tm * 0.46)); vals[3] = 0.80;
        // Anchor 4: sage / ground counterweight lower-left
        pts[4] = vec2(0.16 + 0.12 * sin(tm * 0.39 - scr * 1.1), 0.18 + 0.11 * cos(tm * 0.42)); vals[4] = 0.24;

        float wSum = 0.0;
        float vSum = 0.0;
        for (int i = 0; i < 5; i++) {
          float d = length(uv - pts[i]);
          float w = 1.0 / pow(d + 0.30, 2.75);
          wSum += w;
          vSum += w * vals[i];
        }
        return clamp(vSum / wSum, 0.0, 1.0);
      }

      // 2D hash returning vec2 in [0, 1]
      vec2 hash22(vec2 p) {
        vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
        p3 += dot(p3, p3.yzx + 33.33);
        return fract((p3.xx + p3.yz) * p3.zy);
      }

      // Drifting sunlit botanical micro-particles (2 parallax depth layers)
      float particleLayer(vec2 px, float cellSize, float speedY, float tm, float seed) {
        vec2 p = px + vec2(sin(tm * 0.35 + seed) * 18.0, -tm * speedY);
        vec2 cell = floor(p / cellSize);
        vec2 local = fract(p / cellSize) - 0.5;
        vec2 rnd = hash22(cell + seed);
        // Place 1 soft mote inside ~55% of cells with gentle orbital sway
        float present = step(0.45, rnd.x);
        vec2 offset = (rnd - 0.5) * 0.62 + 0.12 * vec2(sin(tm * 0.9 + rnd.y * 6.28), cos(tm * 0.7 + rnd.x * 6.28));
        float d = length(local - offset);
        float radius = mix(0.032, 0.072, rnd.y);
        float twinkle = 0.55 + 0.45 * sin(tm * 1.8 + rnd.x * 12.0);
        return present * smoothstep(radius, radius * 0.15, d) * twinkle;
      }

      void main() {
        vec2 px = gl_FragCoord.xy / max(u_dpr, 1.0);
        float baseT = shapeCeramicMesh(v_uv, u_time, u_scroll);

        // 1) Flowing dynamic mineral grain (advected gently upward + soft 10fps film cadence)
        vec2 driftPx = px + vec2(sin(u_time * 0.4) * 8.0, -u_time * 12.0);
        vec2 grainCell = floor(driftPx / 1.6);
        float tStep = floor(u_time * 10.0);
        float gFlow = hash21(grainCell) - 0.5;
        float gShimmer = hash21(floor(px / 1.6) + vec2(tStep * 13.7, tStep * 7.3)) - 0.5;
        float g = (gFlow * 0.65 + gShimmer * 0.35) * 0.145;

        float t = clamp(baseT + g, 0.0, 1.0);

        vec3 colLight = sampleOklab(t, u_lightCols);
        vec3 colDark  = sampleOklab(t, u_darkCols);
        vec3 col = mix(colLight, colDark, u_dark);

        // 2) Luminous drifting botanical micro-particles (takes local OKLab color)
        float m1 = particleLayer(px, 46.0, 14.0, u_time, 11.3);
        float m2 = particleLayer(px, 74.0, 9.0,  u_time, 37.9);
        float motes = clamp(m1 * 0.55 + m2 * 0.75, 0.0, 1.0);
        vec3 moteLight = mix(vec3(0.18, 0.38, 0.28), vec3(0.99, 0.99, 0.97), 0.72);
        vec3 moteDark  = vec3(0.86, 0.92, 0.85);
        vec3 moteCol = mix(moteLight, moteDark, u_dark);
        col = mix(col, moteCol, motes * mix(0.42, 0.34, u_dark));

        // Invisible anti-banding micro-dither
        float micro = (hash21(gl_FragCoord.xy + 19.3) - 0.5) / 255.0;
        outColor = vec4(clamp(col + micro, 0.0, 1.0), 1.0);
      }
    `;

    function compile(type, src) {
      const s = gl.createShader(type);
      gl.shaderSource(s, src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
        gl.deleteShader(s);
        return null;
      }
      return s;
    }

    const vs = compile(gl.VERTEX_SHADER, vsSrc);
    const fs = compile(gl.FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) return;

    const prog = gl.createProgram();
    gl.attachShader(prog, vs);
    gl.attachShader(prog, fs);
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) return;

    const buf = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buf);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
    const locPos = gl.getAttribLocation(prog, "a_pos");
    gl.enableVertexAttribArray(locPos);
    gl.vertexAttribPointer(locPos, 2, gl.FLOAT, false, 0, 0);

    const uRes = gl.getUniformLocation(prog, "u_res");
    const uDpr = gl.getUniformLocation(prog, "u_dpr");
    const uTime = gl.getUniformLocation(prog, "u_time");
    const uScroll = gl.getUniformLocation(prog, "u_scroll");
    const uDark = gl.getUniformLocation(prog, "u_dark");
    const uLightCols = gl.getUniformLocation(prog, "u_lightCols");
    const uDarkCols = gl.getUniformLocation(prog, "u_darkCols");

    function packHex(list) {
      const out = new Float32Array(18);
      list.forEach((h, i) => {
        const c = h.replace("#", "");
        out[i * 3 + 0] = parseInt(c.slice(0, 2), 16) / 255;
        out[i * 3 + 1] = parseInt(c.slice(2, 4), 16) / 255;
        out[i * 3 + 2] = parseInt(c.slice(4, 6), 16) / 255;
      });
      return out;
    }

    // Exact Starlight Plugin UI Palettes (src/ui/Theme.h Light & Dark)
    const lightPalette = packHex(["#ECEEEB", "#DCE8D7", "#8CC4A3", "#E0A878", "#AE9EE0", "#ECEEEB"]);
    const darkPalette  = packHex(["#111313", "#1A2520", "#28523F", "#4B916B", "#8E6340", "#111313"]);

    let darkMix = currentTheme === "dark" ? 1 : 0;
    let scrollNorm = 0;
    let startTime = performance.now();
    let paused = false;

    function updateScroll() {
      const maxS = Math.max(1, document.documentElement.scrollHeight - window.innerHeight);
      scrollNorm = Math.max(0, Math.min(1, window.scrollY / maxS));
    }
    window.addEventListener("scroll", updateScroll, { passive: true });
    updateScroll();

    document.addEventListener("visibilitychange", () => {
      paused = document.hidden;
    });

    function render(now) {
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      const w = Math.max(1, Math.round(window.innerWidth * dpr));
      const h = Math.max(1, Math.round(window.innerHeight * dpr));
      if (canvas.width !== w || canvas.height !== h) {
        canvas.width = w;
        canvas.height = h;
      }

      const targetDark = currentTheme === "dark" ? 1 : 0;
      darkMix += (targetDark - darkMix) * 0.14;
      if (Math.abs(targetDark - darkMix) < 0.002) darkMix = targetDark;

      gl.viewport(0, 0, w, h);
      gl.useProgram(prog);
      gl.uniform2f(uRes, w, h);
      gl.uniform1f(uDpr, dpr);
      gl.uniform1f(uTime, prefersReducedMotion ? 3.5 : (now - startTime) * 0.001);
      gl.uniform1f(uScroll, prefersReducedMotion ? 0.0 : scrollNorm);
      gl.uniform1f(uDark, darkMix);
      gl.uniform3fv(uLightCols, lightPalette);
      gl.uniform3fv(uDarkCols, darkPalette);
      gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    }

    function loop(now) {
      if (!paused) render(now);
      if (!prefersReducedMotion) requestAnimationFrame(loop);
    }

    render(startTime);
    if (!prefersReducedMotion) {
      requestAnimationFrame(loop);
    } else {
      themeBtn?.addEventListener("click", () => setTimeout(() => render(performance.now()), 20));
    }
    window.addEventListener("resize", () => render(performance.now()));
  })();

  // --------------------------------------------------------------------------
  // --------------------------------------------------------------------------
  // 1b. Gravity Controls: Liquid Droplet Gliders, Nav Seed, & ±3px Magnetism
  // --------------------------------------------------------------------------
  const segGroups = Array.from(document.querySelectorAll(".flat-seg"));
  const gliders = new Map();
  const gliderRects = new Map();
  const gliderTimers = new Map();

  segGroups.forEach((seg) => {
    const glider = document.createElement("span");
    glider.className = "seg-glider";
    glider.setAttribute("aria-hidden", "true");
    seg.prepend(glider);
    seg.classList.add("has-glider");
    gliders.set(seg, glider);
  });

  function syncGlider(seg, liquidAnimate) {
    const glider = gliders.get(seg);
    const active = seg.querySelector(".flat-btn.is-active");
    if (!glider || !active) return;

    // Hide glider cleanly if flex wrapped to 2 rows on tiny screens
    if (active.offsetTop > 6) {
      glider.style.opacity = "0";
      seg.classList.remove("has-glider");
      return;
    }

    seg.classList.add("has-glider");
    const newLeft = active.offsetLeft;
    const newWidth = active.offsetWidth;
    const prev = gliderRects.get(seg);

    if (gliderTimers.has(seg)) {
      clearTimeout(gliderTimers.get(seg));
      gliderTimers.delete(seg);
    }

    glider.style.opacity = "1";

    // Two-phase liquid droplet stretch-and-settle when switching options
    if (
      liquidAnimate &&
      !prefersReducedMotion &&
      prev &&
      Math.abs(newLeft - prev.left) > 4
    ) {
      const movingRight = newLeft > prev.left;
      const spanStart = Math.min(prev.left, newLeft);
      const spanEnd = Math.max(prev.left + prev.width, newLeft + newWidth);
      const bridgeLeft = movingRight ? spanStart + prev.width * 0.18 : spanStart;
      const bridgeWidth = Math.min(
        spanEnd - bridgeLeft,
        newWidth + Math.abs(newLeft - prev.left) * 0.72
      );

      glider.classList.add("is-stretching");
      glider.style.width = `${bridgeWidth}px`;
      glider.style.transform = `translate3d(${bridgeLeft}px, 0, 0) scaleY(0.86)`;

      const tid = setTimeout(() => {
        glider.classList.remove("is-stretching");
        glider.style.width = `${newWidth}px`;
        glider.style.transform = `translate3d(${newLeft}px, 0, 0) scaleY(1)`;
        gliderTimers.delete(seg);
      }, 105);
      gliderTimers.set(seg, tid);
    } else {
      glider.classList.remove("is-stretching");
      glider.style.width = `${newWidth}px`;
      glider.style.transform = `translate3d(${newLeft}px, 0, 0) scaleY(1)`;
    }

    gliderRects.set(seg, { left: newLeft, width: newWidth });
  }

  function syncAllGliders() {
    segGroups.forEach((seg) => syncGlider(seg, false));
  }

  // Central Navigation Seed Indicator (tracks scroll section + hover preview)
  const siteNav = document.getElementById("siteNav");
  const navSeed = document.getElementById("navSeed");
  const navLinks = siteNav ? Array.from(siteNav.querySelectorAll("a[data-nav-target]")) : [];
  let activeNavKey = "axis";
  let hoveredNavLink = null;

  function placeNavSeed(link) {
    if (!navSeed || !link || !siteNav || siteNav.offsetParent === null) return;
    const x = link.offsetLeft + link.offsetWidth * 0.5 - 2.5;
    navSeed.style.transform = `translate3d(${x.toFixed(1)}px, 0, 0)`;
    navSeed.classList.add("is-ready");
  }

  function syncNavSeed() {
    const activeLink = navLinks.find((l) => l.dataset.navTarget === activeNavKey) || navLinks[0];
    navLinks.forEach((l) => l.classList.toggle("is-current", l === activeLink));
    placeNavSeed(hoveredNavLink || activeLink);
  }

  navLinks.forEach((link) => {
    link.addEventListener("pointerenter", () => {
      hoveredNavLink = link;
      placeNavSeed(link);
    });
    link.addEventListener("focus", () => {
      hoveredNavLink = link;
      placeNavSeed(link);
    });
    link.addEventListener("click", () => {
      activeNavKey = link.dataset.navTarget || "axis";
      syncNavSeed();
    });
  });

  siteNav?.addEventListener("pointerleave", () => {
    hoveredNavLink = null;
    syncNavSeed();
  });

  // Track which major section is in view for the nav seed
  if ("IntersectionObserver" in window && navLinks.length) {
    const navTargets = [
      { key: "axis", el: document.getElementById("axis") },
      { key: "relay", el: document.getElementById("chapter-relay") },
      { key: "interface", el: document.getElementById("interface") },
      { key: "formats", el: document.getElementById("formats") }
    ].filter((item) => item.el);

    const navIo = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (entry.isIntersecting) {
            const found = navTargets.find((item) => item.el === entry.target);
            if (found && found.key !== activeNavKey) {
              activeNavKey = found.key;
              syncNavSeed();
            }
          }
        });
      },
      { rootMargin: "-28% 0px -48% 0px", threshold: 0.05 }
    );
    navTargets.forEach((item) => navIo.observe(item.el));
  }

  // Subtle ±3px Magnetic Attraction (fine pointer only, disabled on reduced motion)
  if (!prefersReducedMotion && window.matchMedia("(pointer: fine)").matches) {
    document.querySelectorAll(".gravity-magnet").forEach((el) => {
      el.addEventListener("pointermove", (e) => {
        const r = el.getBoundingClientRect();
        const nx = (e.clientX - (r.left + r.width * 0.5)) / (r.width * 0.5);
        const ny = (e.clientY - (r.top + r.height * 0.5)) / (r.height * 0.5);
        const dx = Math.max(-3, Math.min(3, nx * 3));
        const dy = Math.max(-3, Math.min(3, ny * 2.5));
        el.style.setProperty("--mag-x", `${dx.toFixed(2)}px`);
        el.style.setProperty("--mag-y", `${dy.toFixed(2)}px`);
      });
      el.addEventListener("pointerleave", () => {
        el.style.setProperty("--mag-x", "0px");
        el.style.setProperty("--mag-y", "0px");
      });
    });
  }

  window.addEventListener("resize", () =>
    requestAnimationFrame(() => {
      syncAllGliders();
      syncNavSeed();
    })
  );
  if (document.fonts && document.fonts.ready) {
    document.fonts.ready.then(() =>
      requestAnimationFrame(() => {
        syncAllGliders();
        syncNavSeed();
      })
    );
  }

  // Scroll Progress Bar
  const scrollProgressEl = document.getElementById("scrollProgress");
  if (scrollProgressEl) {
    let spTick = false;
    function updateScrollProgress() {
      spTick = false;
      const doc = document.documentElement;
      const maxScroll = Math.max(1, doc.scrollHeight - window.innerHeight);
      const pct = Math.max(0, Math.min(1, window.scrollY / maxScroll));
      scrollProgressEl.style.transform = `scaleX(${pct.toFixed(4)})`;
    }
    window.addEventListener(
      "scroll",
      () => {
        if (!spTick) {
          spTick = true;
          requestAnimationFrame(updateScrollProgress);
        }
      },
      { passive: true }
    );
    updateScrollProgress();
  }

  // Scroll-triggered axis stems & section reveals
  const motionEls = document.querySelectorAll(".stem-reveal, .motion-reveal");
  if (!prefersReducedMotion && "IntersectionObserver" in window) {
    const mIo = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (entry.isIntersecting) {
            entry.target.classList.add("is-in");
            mIo.unobserve(entry.target);
          }
        });
      },
      { threshold: 0.12, rootMargin: "0px 0px -24px 0px" }
    );
    motionEls.forEach((el) => mIo.observe(el));
  } else {
    motionEls.forEach((el) => el.classList.add("is-in"));
  }

  themeBtn?.addEventListener("click", () => applyTheme(currentTheme === "light" ? "dark" : "light"));

  document.querySelectorAll("#langSeg [data-lang-opt]").forEach((btn) => {
    btn.addEventListener("click", () => {
      const nextLang = btn.getAttribute("data-lang-opt");
      if (nextLang && nextLang !== currentLang) {
        applyLanguage(nextLang, true);
      }
    });
  });

  // Mobile menu
  const menuBtn = document.getElementById("menuToggle");
  const mobileNav = document.getElementById("mobileNav");
  if (menuBtn && mobileNav) {
    menuBtn.addEventListener("click", () => {
      const open = !mobileNav.hidden;
      mobileNav.hidden = open;
      menuBtn.setAttribute("aria-expanded", String(!open));
    });
    mobileNav.querySelectorAll("a").forEach((link) => {
      link.addEventListener("click", () => {
        mobileNav.hidden = true;
        menuBtn.setAttribute("aria-expanded", "false");
      });
    });
  }

  // --------------------------------------------------------------------------
  // 2. Scroll-Driven Central Axis Chapter Observer
  // --------------------------------------------------------------------------
  let activeChapter = 0;
  const chapterIndicator = document.getElementById("chapterIndicator");
  const storyCards = Array.from(document.querySelectorAll(".story-card"));

  function updateChapterIndicator() {
    if (!chapterIndicator) return;
    const keys = ["ch1Name", "ch2Name", "ch3Name", "ch4Name"];
    const nums = ["01", "02", "03", "04"];
    chapterIndicator.textContent = `${nums[activeChapter]} · ${t(keys[activeChapter])}`;
  }

  if ("IntersectionObserver" in window && storyCards.length) {
    const chIo = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (entry.isIntersecting) {
            const idx = parseInt(entry.target.getAttribute("data-chapter") || "0", 10);
            if (idx !== activeChapter) {
              activeChapter = idx;
              if (organism && organism.onChapterChange) organism.onChapterChange(idx);
            }
            storyCards.forEach((c) => {
              c.classList.toggle("is-active", parseInt(c.getAttribute("data-chapter") || "0", 10) === idx);
            });
            updateChapterIndicator();
          }
        });
      },
      { rootMargin: "-32% 0px -38% 0px", threshold: 0.1 }
    );
    storyCards.forEach((c) => chIo.observe(c));
  }

  // --------------------------------------------------------------------------
  // 3. WebGL2 Metaball + Refraction Ripple Shader + Verlet LFOs + Web Audio
  // --------------------------------------------------------------------------
  function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
      a |= 0;
      a = (a + 0x6d2b79f5) | 0;
      let r = Math.imul(a ^ (a >>> 15), 1 | a);
      r = (r + Math.imul(r ^ (r >>> 7), 61 | r)) ^ r;
      return ((r ^ (r >>> 14)) >>> 0) / 4294967296;
    };
  }

  // Helper: 10-node Verlet chain for organic flexible LFO threads
  function createVerletChain(nodesCount, x0, y0, x1, y1) {
    const pts = [];
    for (let i = 0; i < nodesCount; i++) {
      const f = i / (nodesCount - 1);
      const x = x0 + (x1 - x0) * f;
      const y = y0 + (y1 - y0) * f;
      pts.push({ x, y, ox: x, oy: y });
    }
    return pts;
  }

  function stepVerletChain(pts, x0, y0, x1, y1, swayY) {
    const n = pts.length;
    const totalDist = Math.hypot(x1 - x0, y1 - y0);
    const segLen = (totalDist * 1.04) / (n - 1);

    for (let i = 1; i < n - 1; i++) {
      const p = pts[i];
      const vx = (p.x - p.ox) * 0.88;
      const vy = (p.y - p.oy) * 0.88;
      p.ox = p.x;
      p.oy = p.y;
      p.x += vx;
      p.y += vy + 0.14 + swayY * Math.sin((i / n) * Math.PI);
    }

    for (let iter = 0; iter < 4; iter++) {
      pts[0].x = x0;
      pts[0].y = y0;
      pts[n - 1].x = x1;
      pts[n - 1].y = y1;

      for (let i = 0; i < n - 1; i++) {
        const a = pts[i];
        const b = pts[i + 1];
        const dx = b.x - a.x;
        const dy = b.y - a.y;
        const d = Math.hypot(dx, dy) || 0.001;
        const diff = (d - segLen) / d;
        if (i === 0) {
          b.x -= dx * diff;
          b.y -= dy * diff;
        } else if (i === n - 2) {
          a.x += dx * diff;
          a.y += dy * diff;
        } else {
          a.x += dx * diff * 0.5;
          a.y += dy * diff * 0.5;
          b.x -= dx * diff * 0.5;
          b.y -= dy * diff * 0.5;
        }
      }
    }
  }

  // WebGL2 Metaball & Ripple Field Renderer
  function createWebGLField(canvas) {
    const gl = canvas.getContext("webgl2", { antialias: true, alpha: false, premultipliedAlpha: false });
    if (!gl) return null;

    const vsSource = `#version 300 es
      in vec2 a_pos;
      out vec2 v_uv;
      void main() {
        v_uv = a_pos * 0.5 + 0.5;
        gl_Position = vec4(a_pos, 0.0, 1.0);
      }
    `;

    const fsSource = `#version 300 es
      precision highp float;
      in vec2 v_uv;
      out vec4 outColor;

      uniform vec2 u_res;
      uniform float u_time;
      uniform float u_dark;
      uniform float u_chapter;
      uniform vec4 u_orbs[4];     // xy = normalized pos (y top-down), z = radius, w = pulse
      uniform vec3 u_colors[4];
      uniform vec4 u_ripple;      // xy = center, z = radius, w = alpha
      uniform float u_nucleusR;
      uniform float u_collide;

      // Polynomial smooth minimum for organic metaball surface tension
      float smin(float a, float b, float k) {
        float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
        return mix(b, a, h) - k * h * (1.0 - h);
      }

      void main() {
        vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
        float aspect = u_res.x / max(u_res.y, 1.0);
        vec2 p = (uv - 0.5) * vec2(aspect, 1.0);

        // Expanding water/acoustic refraction ripple distortion
        vec2 rp = (u_ripple.xy - 0.5) * vec2(aspect, 1.0);
        float rd = length(p - rp);
        float wave = sin((rd - u_ripple.z) * 42.0) * exp(-abs(rd - u_ripple.z) * 14.0) * u_ripple.w;
        vec2 pDist = p + normalize(p - rp + 1e-4) * wave * 0.012;

        // Central COLLIDE nucleus SDF
        float dCenter = length(pDist) - u_nucleusR;

        // Smooth-union metaball field across center + 4 spores
        float field = dCenter;
        vec3 blendCol = mix(vec3(0.24, 0.38, 0.31), vec3(0.49, 0.65, 0.55), u_dark);
        float weightSum = 0.001;
        vec3 colAccum = vec3(0.0);

        // Smoothness k increases slightly when in Gravity chapter
        float smoothK = mix(0.11, 0.145, step(u_chapter, 0.5));

        for (int i = 0; i < 4; i++) {
          vec2 op = (u_orbs[i].xy - 0.5) * vec2(aspect, 1.0);
          float r = u_orbs[i].z;
          float ang = atan(pDist.y - op.y, pDist.x - op.x);
          float breath = 0.0045 * sin(ang * 3.0 + u_time * 1.5 + float(i) * 1.7);
          float dOrb = length(pDist - op) - (r + breath);
          field = smin(field, dOrb, smoothK);

          float w = exp(-max(dOrb, 0.0) * 10.5) * (1.0 + u_orbs[i].w * 0.7);
          colAccum += u_colors[i] * w;
          weightSum += w;
        }

        vec3 sporeTint = colAccum / weightSum;

        // Ground color: warm stone-paper (light) or warm charcoal (dark)
        vec3 bgLight = vec3(0.957, 0.957, 0.941);
        vec3 bgDark  = vec3(0.086, 0.086, 0.078);
        vec3 bg = mix(bgLight, bgDark, u_dark);

        // Organic topographic contour isolines derived from scalar metaball field
        float contourFreq = 26.0;
        float iso = abs(fract(field * contourFreq) - 0.5);
        float lineWidth = 0.035;
        float contour = 1.0 - smoothstep(0.0, lineWidth, iso);
        float contourMask = smoothstep(0.42, 0.02, field) * step(0.0, field);
        vec3 contourCol = mix(vec3(0.12, 0.15, 0.13), vec3(0.88, 0.87, 0.84), u_dark);
        float contourAlpha = mix(0.09, 0.14, step(u_chapter, 0.5));

        vec3 col = mix(bg, contourCol, contour * contourMask * contourAlpha);

        // Soft optical aura around metaball membrane
        float aura = exp(-max(field, 0.0) * 14.0);
        col = mix(col, sporeTint, aura * mix(0.18, 0.24, u_dark));

        // Translucent metaball interior fill
        float inside = 1.0 - smoothstep(-0.004, 0.004, field);
        float fillAlpha = mix(0.22, 0.26, u_dark);
        col = mix(col, sporeTint, inside * fillAlpha);

        // Crisp organic membrane edge
        float edge = 1.0 - smoothstep(0.0, 0.0055, abs(field));
        col = mix(col, sporeTint, edge * 0.82);

        // Ripple highlight ring
        float ring = exp(-abs(rd - u_ripple.z) * 55.0) * u_ripple.w;
        col = mix(col, blendCol, ring * 0.45);

        // Collide subtle bloom at center
        float cGlow = exp(-length(p) * 8.0) * u_collide;
        col = mix(col, blendCol, cGlow * 0.25);

        outColor = vec4(col, 1.0);
      }
    `;

    function compile(type, src) {
      const s = gl.createShader(type);
      gl.shaderSource(s, src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
        gl.deleteShader(s);
        return null;
      }
      return s;
    }

    const vs = compile(gl.VERTEX_SHADER, vsSource);
    const fs = compile(gl.FRAGMENT_SHADER, fsSource);
    if (!vs || !fs) return null;

    const prog = gl.createProgram();
    gl.attachShader(prog, vs);
    gl.attachShader(prog, fs);
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) return null;

    const buf = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buf);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);

    const aPos = gl.getAttribLocation(prog, "a_pos");
    gl.enableVertexAttribArray(aPos);
    gl.vertexAttribPointer(aPos, 2, gl.FLOAT, false, 0, 0);

    const locs = {
      res: gl.getUniformLocation(prog, "u_res"),
      time: gl.getUniformLocation(prog, "u_time"),
      dark: gl.getUniformLocation(prog, "u_dark"),
      chapter: gl.getUniformLocation(prog, "u_chapter"),
      orbs: gl.getUniformLocation(prog, "u_orbs"),
      colors: gl.getUniformLocation(prog, "u_colors"),
      ripple: gl.getUniformLocation(prog, "u_ripple"),
      nucleusR: gl.getUniformLocation(prog, "u_nucleusR"),
      collide: gl.getUniformLocation(prog, "u_collide")
    };

    return {
      render(w, h, time, isDark, chapter, orbData, colorFloats, rippleData, nucleusR, collide) {
        if (canvas.width !== w || canvas.height !== h) {
          canvas.width = w;
          canvas.height = h;
        }
        gl.viewport(0, 0, w, h);
        gl.useProgram(prog);
        gl.uniform2f(locs.res, w, h);
        gl.uniform1f(locs.time, time);
        gl.uniform1f(locs.dark, isDark ? 1.0 : 0.0);
        gl.uniform1f(locs.chapter, chapter);
        gl.uniform4fv(locs.orbs, orbData);
        gl.uniform3fv(locs.colors, colorFloats);
        gl.uniform4fv(locs.ripple, rippleData);
        gl.uniform1f(locs.nucleusR, nucleusR);
        gl.uniform1f(locs.collide, collide);
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
      }
    };
  }

  function hexToRgb01(hex) {
    const clean = hex.replace("#", "").trim();
    if (clean.length !== 6) return [0.3, 0.5, 0.4];
    return [
      parseInt(clean.slice(0, 2), 16) / 255,
      parseInt(clean.slice(2, 4), 16) / 255,
      parseInt(clean.slice(4, 6), 16) / 255
    ];
  }

  // Main Central-Axis Organism Controller
  const organism = (() => {
    const glCanvas = document.getElementById("webglCanvas");
    const ovCanvas = document.getElementById("overlayCanvas");
    const viewport = document.getElementById("organismViewport");
    if (!glCanvas || !ovCanvas || !viewport) return null;

    const glField = createWebGLField(glCanvas);
    const ctx = ovCanvas.getContext("2d");

    const playBtn = document.getElementById("pgPlayBtn");
    const heroListenBtn = document.getElementById("heroListenBtn");
    const playLabel = document.getElementById("pgPlayLabel");
    const collideBtn = document.getElementById("pgCollideBtn");
    const collideRipple = collideBtn?.querySelector(".collide-ripple");
    let collideAngle = 0;
    const rateGroup = document.getElementById("pgRateGroup");
    const routingGroup = document.getElementById("pgRoutingGroup");
    const transitionGroup = document.getElementById("pgTransitionGroup");
    const stepGrid = document.getElementById("pgStepGrid");
    const weightsEl = document.getElementById("pgWeights");
    const readoutEl = document.getElementById("pgReadout");

    const orbs = [
      { id: 0, nx: 0.30, ny: 0.31, scale: 1, scaleVel: 0, frozen: false, pulse: 0, wave: [0.35, 0.72, 0.92, 0.85, 0.68, 0.82, 0.94, 0.62, 0.40] },
      { id: 1, nx: 0.72, ny: 0.34, scale: 1, scaleVel: 0, frozen: false, pulse: 0, wave: [0.95, 0.25, 0.58, 0.22, 0.88, 0.30, 0.48, 0.18, 0.76] },
      { id: 2, nx: 0.35, ny: 0.72, scale: 1, scaleVel: 0, frozen: false, pulse: 0, wave: [0.86, 0.70, 0.54, 0.42, 0.80, 0.60, 0.44, 0.30, 0.22] },
      { id: 3, nx: 0.68, ny: 0.71, scale: 1, scaleVel: 0, frozen: false, pulse: 0, wave: [0.38, 0.54, 0.72, 0.84, 0.76, 0.68, 0.78, 0.60, 0.44] }
    ];

    const lfoChain1 = createVerletChain(10, 44, 150, 200, 140);
    const lfoChain2 = createVerletChain(10, 44, 290, 340, 220);
    const stemPulses = [];

    const state = {
      playing: false,
      hasInteracted: false,
      seed: 204821,
      rate: "1/8",
      routing: "gravity",
      transition: "xfade",
      step: 0,
      sequence: new Array(16).fill(0),
      slicePick: new Array(16).fill(0),
      draggingOrb: null,
      hoverOrb: null,
      hoverCenter: false,
      nucleusScale: 1,
      nucleusVel: 0,
      collideFlash: 0,
      ripple: { nx: 0.5, ny: 0.5, r: 0.0, alpha: 0.0 },
      time: 0,
      timerId: null
    };

    // Botanica Web Audio Synthesizer
    let audioCtx = null;
    let activeGainNode = null;
    let activeStopNodes = [];

    function ensureAudio() {
      if (!audioCtx) {
        const AudioCtor = window.AudioContext || window.webkitAudioContext;
        if (!AudioCtor) return null;
        audioCtx = new AudioCtor();
      }
      if (audioCtx.state === "suspended") audioCtx.resume();
      return audioCtx;
    }

    function triggerSliceAudio(laneIndex, sliceIndex, stepDurationSec) {
      const ac = ensureAudio();
      if (!ac) return;
      const now = ac.currentTime;
      const fadeSec = state.transition === "xfade" ? 0.008 : 0.0015;

      if (activeGainNode) {
        try {
          activeGainNode.gain.cancelScheduledValues(now);
          activeGainNode.gain.setValueAtTime(Math.max(activeGainNode.gain.value, 0.0001), now);
          activeGainNode.gain.linearRampToValueAtTime(0.0001, now + fadeSec);
        } catch (_) {}
      }
      activeStopNodes.forEach((n) => {
        try { n.stop(now + fadeSec + 0.006); } catch (_) {}
      });

      const voiceGain = ac.createGain();
      const gateSec = Math.max(0.06, stepDurationSec * 0.88);
      voiceGain.gain.setValueAtTime(0.0001, now);
      voiceGain.gain.linearRampToValueAtTime(0.16, now + fadeSec);
      voiceGain.gain.setValueAtTime(0.16, now + Math.max(fadeSec + 0.015, gateSec - 0.04));
      voiceGain.gain.exponentialRampToValueAtTime(0.0001, now + gateSec);
      voiceGain.connect(ac.destination);

      const newNodes = [];

      if (laneIndex === 0) {
        const roots = [293.66, 329.63, 369.99, 440.0];
        const f = roots[sliceIndex % roots.length];
        const osc1 = ac.createOscillator();
        const osc2 = ac.createOscillator();
        const filt = ac.createBiquadFilter();
        osc1.type = "triangle";
        osc2.type = "sine";
        osc1.frequency.setValueAtTime(f, now);
        osc2.frequency.setValueAtTime(f * 1.498, now);
        filt.type = "lowpass";
        filt.frequency.setValueAtTime(980 + (sliceIndex % 4) * 220, now);
        osc1.connect(filt);
        osc2.connect(filt);
        filt.connect(voiceGain);
        osc1.start(now);
        osc2.start(now);
        osc1.stop(now + gateSec + 0.02);
        osc2.stop(now + gateSec + 0.02);
        newNodes.push(osc1, osc2);
      } else if (laneIndex === 1) {
        if (sliceIndex % 3 === 0) {
          const osc = ac.createOscillator();
          osc.type = "sine";
          osc.frequency.setValueAtTime(165, now);
          osc.frequency.exponentialRampToValueAtTime(52, now + 0.085);
          osc.connect(voiceGain);
          osc.start(now);
          osc.stop(now + Math.min(gateSec, 0.14));
          newNodes.push(osc);
        } else {
          const bufLen = Math.floor(ac.sampleRate * 0.1);
          const buf = ac.createBuffer(1, bufLen, ac.sampleRate);
          const ch = buf.getChannelData(0);
          for (let i = 0; i < bufLen; i++) {
            ch[i] = (Math.random() * 2 - 1) * Math.exp(-i / (bufLen * 0.25));
          }
          const src = ac.createBufferSource();
          src.buffer = buf;
          const bp = ac.createBiquadFilter();
          bp.type = "bandpass";
          bp.frequency.setValueAtTime(sliceIndex % 2 === 0 ? 2900 : 1450, now);
          bp.Q.setValueAtTime(1.8, now);
          src.connect(bp);
          bp.connect(voiceGain);
          src.start(now);
          src.stop(now + Math.min(gateSec, 0.11));
          newNodes.push(src);
        }
      } else if (laneIndex === 2) {
        const scale = [587.33, 659.25, 739.99, 880.0, 1108.73];
        const f = scale[sliceIndex % scale.length];
        const osc = ac.createOscillator();
        const over = ac.createOscillator();
        const overGain = ac.createGain();
        osc.type = "sine";
        over.type = "triangle";
        osc.frequency.setValueAtTime(f, now);
        over.frequency.setValueAtTime(f * 2, now);
        overGain.gain.setValueAtTime(0.28, now);
        overGain.gain.exponentialRampToValueAtTime(0.001, now + 0.09);
        osc.connect(voiceGain);
        over.connect(overGain);
        overGain.connect(voiceGain);
        osc.start(now);
        over.start(now);
        osc.stop(now + gateSec + 0.02);
        over.stop(now + gateSec + 0.02);
        newNodes.push(osc, over);
      } else {
        const bells = [440.0, 554.37, 659.25, 739.99];
        const f = bells[sliceIndex % bells.length];
        const osc = ac.createOscillator();
        const filt = ac.createBiquadFilter();
        osc.type = "sine";
        osc.frequency.setValueAtTime(f, now);
        osc.frequency.linearRampToValueAtTime(f * 1.008, now + gateSec);
        filt.type = "bandpass";
        filt.frequency.setValueAtTime(1600, now);
        osc.connect(filt);
        filt.connect(voiceGain);
        osc.start(now);
        osc.stop(now + gateSec + 0.02);
        newNodes.push(osc);
      }

      activeGainNode = voiceGain;
      activeStopNodes = newNodes;
    }

    function getThemeColors() {
      const style = getComputedStyle(document.documentElement);
      return {
        bg: style.getPropertyValue("--bg").trim(),
        surface: style.getPropertyValue("--surface").trim(),
        line: style.getPropertyValue("--line").trim(),
        ink: style.getPropertyValue("--ink").trim(),
        inkSecondary: style.getPropertyValue("--ink-secondary").trim(),
        inkMuted: style.getPropertyValue("--ink-muted").trim(),
        accent: style.getPropertyValue("--accent").trim(),
        lfo1: style.getPropertyValue("--lfo-1").trim(),
        lfo2: style.getPropertyValue("--lfo-2").trim(),
        sources: [
          style.getPropertyValue("--src-0").trim(),
          style.getPropertyValue("--src-1").trim(),
          style.getPropertyValue("--src-2").trim(),
          style.getPropertyValue("--src-3").trim()
        ]
      };
    }

    function computeGravityWeights() {
      const raw = orbs.map((orb) => {
        const dist = Math.hypot(orb.nx - 0.5, orb.ny - 0.5);
        return Math.max(0.05, Math.min(1.0, 1.0 - dist * 1.95));
      });
      const sum = raw.reduce((a, b) => a + b, 0) || 1;
      return raw.map((w) => w / sum);
    }

    function regenerateSequence() {
      const rng = mulberry32(state.seed);
      const weights = computeGravityWeights();
      let prevLane = -1;

      for (let i = 0; i < 16; i++) {
        const existing = state.sequence[i];
        if (orbs[existing] && orbs[existing].frozen) {
          prevLane = existing;
          continue;
        }

        let picked = 0;
        if (state.routing === "round-robin") {
          picked = i % orbs.length;
        } else if (state.routing === "random") {
          picked = Math.floor(rng() * orbs.length);
          if (picked === prevLane) picked = (picked + 1 + Math.floor(rng() * (orbs.length - 1))) % orbs.length;
        } else {
          let attempt = 0;
          do {
            const r = rng();
            let acc = 0;
            picked = orbs.length - 1;
            for (let k = 0; k < weights.length; k++) {
              acc += weights[k];
              if (r <= acc) { picked = k; break; }
            }
            attempt++;
          } while (picked === prevLane && attempt < 2);
        }

        state.sequence[i] = picked;
        state.slicePick[i] = Math.floor(rng() * 8);
        prevLane = picked;
      }

      renderSequenceStrip();
      renderWeights();
      updateReadout();
    }

    function renderWeights() {
      if (!weightsEl) return;
      const weights = computeGravityWeights();
      const colors = getThemeColors();
      const names = t("orbNames");
      weightsEl.innerHTML = orbs
        .map((_, i) => {
          const pct = Math.round(weights[i] * 100);
          return `<span class="weight-item"><span class="weight-dot" style="background:${colors.sources[i]}"></span>${names[i]} ${pct}%</span>`;
        })
        .join("");
    }

    function renderSequenceStrip() {
      if (!stepGrid) return;
      const colors = getThemeColors();
      stepGrid.innerHTML = state.sequence
        .map((laneIdx, stepIdx) => {
          const color = colors.sources[laneIdx];
          const bars = orbs[laneIdx].wave;
          const isCurrent = state.playing && stepIdx === state.step;
          const rects = bars
            .map((h, bi) => {
              const bh = Math.max(4, h * 24);
              const y = (26 - bh) / 2;
              return `<rect x="${bi * 5 + 1}" y="${y.toFixed(1)}" width="3" height="${bh.toFixed(1)}" rx="1.2" fill="${color}" opacity="0.88"/>`;
            })
            .join("");
          return `<div class="step-cell${isCurrent ? " is-current" : ""}" role="listitem" style="background:color-mix(in srgb, ${color} 12%, var(--bg))" data-step="${stepIdx}">
            <svg viewBox="0 0 46 26" aria-hidden="true">${rects}</svg>
          </div>`;
        })
        .join("");
    }

    function updateReadout() {
      if (!readoutEl) return;
      const modeName =
        state.routing === "gravity" ? t("pgGravity") : state.routing === "round-robin" ? t("pgRoundRobin") : t("pgRandom");
      const transName = state.transition === "xfade" ? t("pgXfade") : t("pgChoke");
      readoutEl.textContent = `${state.rate} · 116 BPM · ${modeName} · ${transName}`;
    }

    function getStepMs() {
      switch (state.rate) {
        case "1/4": return 517.24;
        case "1/16": return 129.31;
        case "1/8T": return 172.41;
        case "1/8":
        default: return 258.62;
      }
    }

    function triggerRipple(nx, ny) {
      state.ripple.nx = nx;
      state.ripple.ny = ny;
      state.ripple.r = 0.02;
      state.ripple.alpha = 1.0;
    }

    function tickStep() {
      const laneIdx = state.sequence[state.step];
      const sliceIdx = state.slicePick[state.step];
      const orb = orbs[laneIdx];
      const colors = getThemeColors();

      orb.pulse = 1.0;
      orb.scaleVel += 0.14;
      state.nucleusVel += 0.04;
      triggerRipple(orb.nx, orb.ny);
      if (!prefersReducedMotion && stemPulses.length < 10) {
        stemPulses.push({ orbIdx: laneIdx, t: 0, color: colors.sources[laneIdx] });
      }

      triggerSliceAudio(laneIdx, sliceIdx, getStepMs() / 1000);

      // Live 4-bar waveform inside Listen button tinted by active sound spore
      if (playBtn) {
        playBtn.style.setProperty("--active-lane-color", colors.sources[laneIdx]);
        const w = orb.wave;
        const offset = sliceIdx % w.length;
        for (let b = 0; b < 4; b++) {
          const val = 0.25 + w[(offset + b * 2) % w.length] * 0.75;
          playBtn.style.setProperty(`--eq-${b}`, val.toFixed(2));
        }
      }

      if (stepGrid) {
        stepGrid.querySelectorAll(".step-cell").forEach((cell, idx) => {
          cell.classList.toggle("is-current", idx === state.step);
        });
      }

      state.step = (state.step + 1) % 16;
    }

    function restartClockIfPlaying() {
      if (!state.playing) return;
      clearInterval(state.timerId);
      state.timerId = setInterval(tickStep, getStepMs());
    }

    function setPlaying(play) {
      state.playing = play;
      state.hasInteracted = true;
      if (playBtn) {
        playBtn.setAttribute("aria-pressed", String(play));
        playBtn.classList.toggle("is-playing", play);
      }
      if (playLabel) playLabel.textContent = play ? t("pgStop") : t("pgPlay");

      if (play) {
        ensureAudio();
        tickStep();
        state.timerId = setInterval(tickStep, getStepMs());
      } else {
        clearInterval(state.timerId);
        state.timerId = null;
        if (stepGrid) {
          stepGrid.querySelectorAll(".step-cell.is-current").forEach((c) => c.classList.remove("is-current"));
        }
      }
    }

    function triggerCollide() {
      state.hasInteracted = true;
      state.seed = (state.seed * 1664525 + 1013904223) >>> 0;
      state.collideFlash = 1.0;
      state.nucleusScale = 0.86;
      state.nucleusVel = 0.22;
      triggerRipple(0.5, 0.5);

      // Sync ✳︎ rotation + concentric ripple inside Collide button
      if (collideBtn && !prefersReducedMotion) {
        collideAngle += 135;
        collideBtn.style.setProperty("--collide-rot", `${collideAngle}deg`);
        if (collideRipple) {
          collideRipple.classList.remove("is-rippling");
          void collideRipple.offsetWidth;
          collideRipple.classList.add("is-rippling");
        }
      }

      regenerateSequence();
    }

    function renderFrame() {
      const rect = viewport.getBoundingClientRect();
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      const cw = Math.max(300, rect.width);
      const ch = Math.max(260, rect.height);
      const pw = Math.round(cw * dpr);
      const ph = Math.round(ch * dpr);

      const colors = getThemeColors();
      const weights = computeGravityWeights();
      const names = t("orbNames");
      const roles = t("orbRoles");

      // 1. Render GPU WebGL2 Metaball + Refraction Ripple Field
      if (glField) {
        const orbFloats = new Float32Array(16);
        const colFloats = new Float32Array(12);
        for (let i = 0; i < 4; i++) {
          const rNorm = (0.068 + weights[i] * 0.028) * orbs[i].scale + orbs[i].pulse * 0.01;
          orbFloats[i * 4 + 0] = orbs[i].nx;
          orbFloats[i * 4 + 1] = orbs[i].ny;
          orbFloats[i * 4 + 2] = rNorm;
          orbFloats[i * 4 + 3] = orbs[i].pulse;

          const rgb = hexToRgb01(colors.sources[i]);
          colFloats[i * 3 + 0] = rgb[0];
          colFloats[i * 3 + 1] = rgb[1];
          colFloats[i * 3 + 2] = rgb[2];
        }
        const rippleArr = new Float32Array([state.ripple.nx, state.ripple.ny, state.ripple.r, state.ripple.alpha]);
        const nucleusR = (0.088 + state.collideFlash * 0.012) * state.nucleusScale;
        glField.render(pw, ph, state.time, currentTheme === "dark", activeChapter, orbFloats, colFloats, rippleArr, nucleusR, state.collideFlash);
      }

      // 2. Render Crisp 2D Overlay (Verlet LFO Threads, Waveforms, Labels)
      if (ovCanvas.width !== pw || ovCanvas.height !== ph) {
        ovCanvas.width = pw;
        ovCanvas.height = ph;
      }
      ctx.save();
      ctx.scale(dpr, dpr);
      ctx.clearRect(0, 0, cw, ch);

      if (!glField) {
        // Fallback ground if WebGL2 unavailable
        ctx.fillStyle = colors.bg;
        ctx.fillRect(0, 0, cw, ch);
      }

      const cx = cw * 0.5;
      const cy = ch * 0.5;

      // Verlet LFO 1 & 2 flexible threads (more prominent in chapter 2 = Orbital LFOs)
      const lfoBoost = activeChapter === 2 ? 1.0 : 0.6;
      const lfo1Anchor = { x: Math.max(30, cw * 0.075), y: ch * 0.34 };
      const lfo2Anchor = { x: Math.max(30, cw * 0.075), y: ch * 0.66 };
      const orb0Pos = { x: orbs[0].nx * cw, y: orbs[0].ny * ch };

      if (!prefersReducedMotion) {
        stepVerletChain(lfoChain1, lfo1Anchor.x + 15, lfo1Anchor.y, orb0Pos.x, orb0Pos.y, Math.sin(state.time * 2.2) * 0.25);
        stepVerletChain(lfoChain2, lfo2Anchor.x + 15, lfo2Anchor.y, cx, cy, Math.cos(state.time * 1.5) * 0.22);
      }

      function drawChain(pts, color) {
        ctx.strokeStyle = color;
        ctx.lineWidth = activeChapter === 2 ? 1.8 : 1.25;
        ctx.globalAlpha = lfoBoost;
        ctx.beginPath();
        ctx.moveTo(pts[0].x, pts[0].y);
        for (let i = 1; i < pts.length - 1; i++) {
          const xc = (pts[i].x + pts[i + 1].x) * 0.5;
          const yc = (pts[i].y + pts[i + 1].y) * 0.5;
          ctx.quadraticCurveTo(pts[i].x, pts[i].y, xc, yc);
        }
        ctx.lineTo(pts[pts.length - 1].x, pts[pts.length - 1].y);
        ctx.stroke();
        ctx.globalAlpha = 1;
      }

      drawChain(lfoChain1, colors.lfo1);
      drawChain(lfoChain2, colors.lfo2);

      // LFO handles
      [
        { pos: lfo1Anchor, color: colors.lfo1, label: "LFO 1" },
        { pos: lfo2Anchor, color: colors.lfo2, label: "LFO 2" }
      ].forEach((lfo, idx) => {
        ctx.fillStyle = colors.surface;
        ctx.strokeStyle = lfo.color;
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.arc(lfo.pos.x, lfo.pos.y, 15, 0, Math.PI * 2);
        ctx.fill();
        ctx.stroke();

        ctx.beginPath();
        for (let px = -7; px <= 7; px++) {
          const ph = (px / 7) * Math.PI + state.time * (idx === 0 ? 1.8 : 0.9);
          const py = idx === 0 ? Math.sin(ph) * 4 : Math.sin(ph) >= 0 ? -3.4 : 3.4;
          if (px === -7) ctx.moveTo(lfo.pos.x + px, lfo.pos.y + py);
          else ctx.lineTo(lfo.pos.x + px, lfo.pos.y + py);
        }
        ctx.stroke();

        ctx.fillStyle = colors.inkMuted;
        ctx.font = '500 11px "StarlightLatin", sans-serif';
        ctx.textAlign = "center";
        ctx.fillText(lfo.label, lfo.pos.x, lfo.pos.y + 27);
      });

      // Relay signal beads along stems
      stemPulses.forEach((sp) => {
        const o = orbs[sp.orbIdx];
        const ox = o.nx * cw;
        const oy = o.ny * ch;
        const px = ox + (cx - ox) * sp.t;
        const py = oy + (cy - oy) * sp.t;
        ctx.fillStyle = sp.color;
        ctx.globalAlpha = (1 - sp.t) * 0.92;
        ctx.beginPath();
        ctx.arc(px, py, 3.6, 0, Math.PI * 2);
        ctx.fill();
      });
      ctx.globalAlpha = 1;

      // Center COLLIDE label (Inter for EN, Noto Sans SC for ZH, never < 11px)
      const canvasFontStack = currentLang === "zh" ? '"StarlightLatin", "StarlightCJK", sans-serif' : '"StarlightLatin", sans-serif';
      ctx.fillStyle = colors.ink;
      ctx.font = '600 17px "StarlightLatin", sans-serif';
      ctx.textAlign = "center";
      ctx.fillText("*", cx, cy - 1);
      ctx.font = `600 11px ${canvasFontStack}`;
      ctx.fillStyle = colors.inkSecondary;
      ctx.fillText(t("pgCollideLabel"), cx, cy + 15);

      // Spore internal waveforms, freeze rings, and labels
      orbs.forEach((orb, i) => {
        const ox = orb.nx * cw;
        const oy = orb.ny * ch;
        const col = colors.sources[i];
        const rPx = (0.068 + weights[i] * 0.028) * ch * orb.scale;

        // Frozen dashed indicator ring
        if (orb.frozen || activeChapter === 3) {
          ctx.save();
          ctx.strokeStyle = col;
          ctx.lineWidth = orb.frozen ? 1.6 : 1.0;
          ctx.globalAlpha = orb.frozen ? 0.9 : 0.35;
          ctx.setLineDash([4, 4]);
          ctx.beginPath();
          ctx.arc(ox, oy, rPx + 6, 0, Math.PI * 2);
          ctx.stroke();
          ctx.restore();
        }

        // Internal waveform bars
        const barCount = orb.wave.length;
        const totalW = rPx * 1.15;
        const stepX = totalW / barCount;
        ctx.fillStyle = col;
        ctx.globalAlpha = 0.92;
        orb.wave.forEach((amp, bi) => {
          const bh = Math.max(3.5, amp * rPx * 0.72 * (1 + orb.pulse * 0.22));
          const bx = ox - totalW / 2 + bi * stepX + 1;
          ctx.fillRect(bx, oy - bh / 2, Math.max(2, stepX - 2), bh);
        });
        ctx.globalAlpha = 1;

        if (i === 0 && !state.hasInteracted && !prefersReducedMotion) {
          ctx.fillStyle = colors.inkMuted;
          ctx.font = `500 11px ${canvasFontStack}`;
          ctx.textAlign = "center";
          ctx.fillText(t("pgDragCue"), ox, oy - rPx - 10);
        }

        const pct = Math.round(weights[i] * 100);
        ctx.fillStyle = colors.ink;
        ctx.font = `500 12.5px ${canvasFontStack}`;
        ctx.textAlign = "center";
        ctx.fillText(names[i], ox, oy + rPx + 18);

        ctx.fillStyle = orb.frozen ? col : colors.inkMuted;
        ctx.font = `400 11px ${canvasFontStack}`;
        const sub = orb.frozen ? `${t("pgFrozenTag")} · ${pct}%` : `${roles[i]} · ${pct}%`;
        ctx.fillText(sub, ox, oy + rPx + 32);
      });

      ctx.restore();
    }

    function stepPhysics() {
      if (!prefersReducedMotion) state.time += 0.016;

      const nForce = (1.0 - state.nucleusScale) * 0.22;
      state.nucleusVel = (state.nucleusVel + nForce) * 0.72;
      state.nucleusScale += state.nucleusVel;
      if (Math.abs(1 - state.nucleusScale) < 0.001 && Math.abs(state.nucleusVel) < 0.001) {
        state.nucleusScale = 1;
        state.nucleusVel = 0;
      }

      state.collideFlash = Math.max(0, state.collideFlash - 0.05);

      if (state.ripple.alpha > 0.005) {
        state.ripple.r += 0.012;
        state.ripple.alpha *= 0.94;
      } else {
        state.ripple.alpha = 0;
      }

      orbs.forEach((o) => {
        const f = (1.0 - o.scale) * 0.24;
        o.scaleVel = (o.scaleVel + f) * 0.72;
        o.scale += o.scaleVel;
        if (Math.abs(1 - o.scale) < 0.001 && Math.abs(o.scaleVel) < 0.001) {
          o.scale = 1;
          o.scaleVel = 0;
        }
        o.pulse = Math.max(0, o.pulse - 0.065);
      });

      for (let i = stemPulses.length - 1; i >= 0; i--) {
        stemPulses[i].t += 0.06;
        if (stemPulses[i].t >= 1) stemPulses.splice(i, 1);
      }
    }

    function animate() {
      stepPhysics();
      renderFrame();
      requestAnimationFrame(animate);
    }

    // Pointer Interaction on Overlay Canvas
    function pointerCoords(e) {
      const rect = ovCanvas.getBoundingClientRect();
      return { x: e.clientX - rect.left, y: e.clientY - rect.top, w: rect.width, h: rect.height };
    }

    function hitTestOrb(x, y, w, h) {
      for (let i = orbs.length - 1; i >= 0; i--) {
        if (Math.hypot(x - orbs[i].nx * w, y - orbs[i].ny * h) <= 44) return i;
      }
      return null;
    }

    function hitTestCenter(x, y, w, h) {
      return Math.hypot(x - w * 0.5, y - h * 0.5) <= 42;
    }

    ovCanvas.addEventListener("pointerdown", (e) => {
      const { x, y, w, h } = pointerCoords(e);
      const orbIdx = hitTestOrb(x, y, w, h);
      if (orbIdx !== null) {
        state.hasInteracted = true;
        state.draggingOrb = orbIdx;
        orbs[orbIdx].scale = 0.9;
        ovCanvas.classList.add("is-dragging");
        ovCanvas.setPointerCapture(e.pointerId);
        return;
      }
      if (hitTestCenter(x, y, w, h)) triggerCollide();
    });

    ovCanvas.addEventListener("pointermove", (e) => {
      const { x, y, w, h } = pointerCoords(e);
      if (state.draggingOrb !== null) {
        const orb = orbs[state.draggingOrb];
        orb.nx = Math.max(0.16, Math.min(0.88, x / w));
        orb.ny = Math.max(0.16, Math.min(0.84, y / h));
        regenerateSequence();
        return;
      }
      state.hoverOrb = hitTestOrb(x, y, w, h);
      state.hoverCenter = state.hoverOrb === null && hitTestCenter(x, y, w, h);
      ovCanvas.style.cursor = state.hoverOrb !== null ? "grab" : state.hoverCenter ? "pointer" : "default";
    });

    function releaseDrag(e) {
      if (state.draggingOrb !== null) {
        orbs[state.draggingOrb].scaleVel += 0.15;
        state.draggingOrb = null;
        ovCanvas.classList.remove("is-dragging");
        try { ovCanvas.releasePointerCapture(e.pointerId); } catch (_) {}
      }
    }

    ovCanvas.addEventListener("pointerup", releaseDrag);
    ovCanvas.addEventListener("pointercancel", releaseDrag);

    ovCanvas.addEventListener("dblclick", (e) => {
      const { x, y, w, h } = pointerCoords(e);
      const orbIdx = hitTestOrb(x, y, w, h);
      if (orbIdx !== null) {
        state.hasInteracted = true;
        orbs[orbIdx].frozen = !orbs[orbIdx].frozen;
        orbs[orbIdx].scaleVel += 0.14;
        triggerRipple(orbs[orbIdx].nx, orbs[orbIdx].ny);
      }
    });

    document.addEventListener("visibilitychange", () => {
      if (document.hidden && state.playing) setPlaying(false);
    });

    playBtn?.addEventListener("click", () => setPlaying(!state.playing));
    heroListenBtn?.addEventListener("click", () => {
      if (!state.playing) setPlaying(true);
    });
    collideBtn?.addEventListener("click", triggerCollide);

    rateGroup?.querySelectorAll(".flat-btn").forEach((btn) => {
      btn.addEventListener("click", () => {
        rateGroup.querySelectorAll(".flat-btn").forEach((b) => b.classList.remove("is-active"));
        btn.classList.add("is-active");
        state.rate = btn.dataset.rate || "1/8";
        updateReadout();
        restartClockIfPlaying();
        syncGlider(rateGroup, true);
      });
    });

    routingGroup?.querySelectorAll(".flat-btn").forEach((btn) => {
      btn.addEventListener("click", () => {
        routingGroup.querySelectorAll(".flat-btn").forEach((b) => b.classList.remove("is-active"));
        btn.classList.add("is-active");
        state.routing = btn.dataset.routing || "gravity";
        regenerateSequence();
        syncGlider(routingGroup, true);
      });
    });

    transitionGroup?.querySelectorAll(".flat-btn").forEach((btn) => {
      btn.addEventListener("click", () => {
        transitionGroup.querySelectorAll(".flat-btn").forEach((b) => b.classList.remove("is-active"));
        btn.classList.add("is-active");
        state.transition = btn.dataset.transition || "xfade";
        updateReadout();
        syncGlider(transitionGroup, true);
      });
    });

    regenerateSequence();
    animate();

    return {
      onChapterChange(chIdx) {
        if (prefersReducedMotion) return;
        const colors = getThemeColors();
        if (chIdx === 0) {
          // Gravity pulse inward
          triggerRipple(0.5, 0.5);
          orbs.forEach((o) => { o.scaleVel += 0.08; });
        } else if (chIdx === 1) {
          // Visual relay sweep across all 4 spores
          orbs.forEach((o, i) => {
            setTimeout(() => {
              o.pulse = 0.9;
              o.scaleVel += 0.11;
              if (stemPulses.length < 12) stemPulses.push({ orbIdx: i, t: 0, color: colors.sources[i] });
            }, i * 110);
          });
        } else if (chIdx === 2) {
          // Orbital LFO breath ripple on Orb 0 & center
          triggerRipple(orbs[0].nx, orbs[0].ny);
          orbs[0].scaleVel += 0.14;
          state.nucleusVel += 0.1;
        } else if (chIdx === 3) {
          // Harmony & Freeze resonant ring
          triggerRipple(0.5, 0.5);
          state.collideFlash = 0.65;
          orbs.forEach((o) => { o.pulse = 0.6; });
        }
      },
      refreshLabels() {
        if (playLabel) playLabel.textContent = state.playing ? t("pgStop") : t("pgPlay");
        renderWeights();
        updateReadout();
        updateChapterIndicator();
      }
    };
  })();

  applyTheme(currentTheme);
  applyLanguage(currentLang);
})();
