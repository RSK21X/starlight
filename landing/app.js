(() => {
  const $ = s => document.querySelector(s), all = s => [...document.querySelectorAll(s)];
  const themeBtn = $('#theme'), prefersReducedMotion = matchMedia('(prefers-reduced-motion:reduce)').matches;
  const params = new URLSearchParams(location.search);
  let lang = params.get('lang') || localStorage.getItem('starlight_lang') || navigator.language;
  lang = lang.startsWith('zh') ? 'zh' : 'en';
  let currentTheme = localStorage.getItem('starlight_universe_theme') || 'dark';
  const state = { scene:0, transition:'xfade', playing:false, rate:1, routing:0,
    positions:[[-.53,.30],[.43,.46],[-.34,-.54],[.55,-.30]], locks:[false,false,false,false],
    colors:['#f7bc80','#8fe3bc','#b7a8ff','#ffa7ac'], power:[0,0,0,0] };
  const words = () => window.STARLIGHT_I18N[lang];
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

    document.addEventListener("visibilitychange", () => {
      paused = document.hidden;
    });

    function render(now) {
      const dpr = Math.min(window.devicePixelRatio || 1, 1.4);
      const w = Math.max(1, Math.round(window.innerWidth * dpr));
      const h = Math.max(1, Math.round(window.innerHeight * dpr));
      if (canvas.width !== w || canvas.height !== h) {
        canvas.width = w;
        canvas.height = h;
      }

      scrollNorm += ((state.distance ?? state.scene) / 4 - scrollNorm) * .08;
      const targetDark = currentTheme === "dark" ? 1 : 0;
      darkMix += (targetDark - darkMix) * (prefersReducedMotion ? 1 : 0.14);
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

    let lastPaint=0;
    function loop(now) {
      if (!paused && now - lastPaint > 45) {lastPaint=now; render(now)}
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
  // The four source lanes each occupy four two-second slots in the sample bank.
  let audioCtx,bank,loading,bus,spaceSend,playbackId=0,nextTime=0;
  const voices=new Set();
  const audioPath='assets/audio/orbit.mp3?v=2';
  const loadBytes=()=>fetch(audioPath).then(r=>{
    if(!r.ok)throw new Error('Missing sample bank');
    return r.arrayBuffer();
  });
  let bytes=loadBytes().catch(()=>null);
  // Shared stereo room. Keep transients dry for 36 ms and let high frequencies
  // decay first. A fixed seed keeps the same space across visits.
  function createSpace(ac,output){
    const rate=ac.sampleRate;
    const impulse=ac.createBuffer(2,Math.ceil(rate*2.85),rate);
    let seed=3217;
    for(let c=0;c<2;c++){
      const channel=impulse.getChannelData(c);
      let low=0;
      for(let i=Math.round(.036*rate);i<channel.length;i++){
        const t=i/rate-.036;
        seed=(Math.imul(1664525,seed)+1013904223)>>>0;
        const noise=seed/2147483648-1;
        low+=(noise-low)*(1-Math.exp(-2*Math.PI*3900/rate));
        channel[i]=(low+(noise-low)*.36*Math.exp(-4*t))*
          Math.min(1,t/.046)*Math.exp(-2.55*t);
      }
    }
    const send=ac.createBiquadFilter();
    send.type='highpass';send.frequency.value=190;send.Q.value=.65;
    const room=ac.createConvolver();
    room.buffer=impulse;
    send.connect(room).connect(output);
    return send;
  }
  function connectOutput(){
    bus=audioCtx.createGain();
    bus.gain.value=.69;
    const guard=audioCtx.createDynamicsCompressor();
    guard.threshold.value=-6;guard.knee.value=5;guard.ratio.value=5;
    guard.attack.value=.003;guard.release.value=.19;
    bus.connect(guard).connect(audioCtx.destination);
    spaceSend=createSpace(audioCtx,bus);
  }
  async function readyAudio(){
    if(!audioCtx){
      audioCtx=new AudioContext();
      connectOutput();
    }
    if(audioCtx.state!=='running')await audioCtx.resume();
    if(!loading){
      loading=bytes.then(data=>data||loadBytes()).then(data=>audioCtx.decodeAudioData(data))
        .then(decoded=>{bank=decoded}).catch(error=>{
          loading=null;bytes=Promise.resolve(null);throw error;
        });
    }
    return loading;
  }
  function audioError(){
    play(false);
    $('#soundText').textContent=lang==='zh'?'加载失败，点击重试':'Retry audio';
  }
  function sample(lane,slice,start,seconds){
    const source=audioCtx.createBufferSource(),env=audioCtx.createGain();
    source.buffer=bank;
    source.connect(env).connect(bus);
    const soft=state.transition==='xfade';
    const send=audioCtx.createGain();
    send.gain.value=soft?[.26,.085,.34,.31][lane]:0;
    env.connect(send).connect(spaceSend);
    // Stop before a second hit in the recorded drum and bell loops.
    const limit=[1.86,.32,[1.78,.86,.86,.83][slice%4],1.89][lane];
    const duration=soft?Math.min(limit,seconds+[1.12,.15,1.36,1.28][lane]):Math.min(limit,seconds);
    const attack=soft?[.033,.001,.003,.07][lane]:.003;
    const hold=soft?Math.min(seconds*.84,duration*.55):duration-.006;
    const peak=soft?[.91,1,.93,.86][lane]*Math.min(1,Math.sqrt(seconds*3.8)):1;
    env.gain.setValueAtTime(0,start);
    env.gain.linearRampToValueAtTime(peak,start+attack);
    env.gain.setValueAtTime(peak,start+hold);
    if(soft){
      const decay=duration-hold;
      env.gain.linearRampToValueAtTime(peak*.52,start+hold+decay*.33);
      env.gain.exponentialRampToValueAtTime(peak*.018,start+duration-.018);
    }
    env.gain.linearRampToValueAtTime(0,start+duration);
    source.start(start,2*(4*lane+slice%4),duration);
    source.scheduledAt=start;
    voices.add(source);
    source.onended=()=>{voices.delete(source);env.disconnect();send.disconnect()};
  }
  function silence(){
    if(!audioCtx)return;
    const now=audioCtx.currentTime;
    bus.gain.cancelScheduledValues(now);
    bus.gain.setTargetAtTime(0,now,.004);
    for(const v of voices)v.stop(now+.024);
  }
  function openBus(){
    bus.gain.cancelScheduledValues(audioCtx.currentTime);
    bus.gain.setTargetAtTime(.69,audioCtx.currentTime,.004);
  }
  async function audition(i){
    const token=playbackId;
    try{
      await readyAudio();
      if(token!==playbackId||document.hidden)return;
      // Allow a previous planet to ring out during single-note auditions.
      if(voices.size>8)voices.values().next().value.stop(audioCtx.currentTime+.02);
      openBus();
      sample(i,0,audioCtx.currentTime+.008,.65);
    }catch{audioError()}
  }

  const paths=['top','axis','chapter-relay','interface','formats'];
  const views=['canvas','source-inspector','relay-inspector','lfo-inspector','precision-mode','zh-custom-mix'];
  let view=0, step=0, timer, sequence=[], slices=[];
  const planets=all('.planet'), panels=all('section');
  const create=(el,tag='button')=>el.appendChild(document.createElement(tag));
  const steps=Array.from({length:16},()=>create($('#sequence'),'i'));
  const nav=paths.map((_,i)=>{
    const b=create($('nav')); b.onclick=()=>go(i);return b;
  });
  const tabs=views.map((_,i)=>{
    const b=create($('#tabs'));b.onclick=()=>showView(i);return b;
  });
  const choices=words().settings.map((list,row)=>{
    const group=create($('#settings'),'div');
    create(group,'span');
    list.slice(1).forEach((_,i)=>{
      create(group).onclick=()=>{
        if(row===0)state.rate=i;
        if(row===1){state.routing=i;compose()}
        if(row===2)state.transition=i?'xfade':'cut';
        labelChoices();
      };
    });
    return group;
  });
  function labelChoices(){
    choices.forEach((group,r)=>{
      const labels=words().settings[r];
      [...group.children].forEach((el,i)=>{
        el.textContent=labels[i];
        if(i)el.setAttribute('aria-pressed',i-1===[state.rate,state.routing,Number(state.transition==='xfade')][r]);
      });
    });
  }
  function showView(i){
    view=i;
    $('#viewTitle').textContent=words().views[i];
    $('#caption').textContent=words().caps[i];
    tabs.forEach((b,k)=>b.setAttribute('aria-pressed',k===i));
    const img=$('#preview img');
    img.src='assets/images/ui-'+views[i]+'.png';
    img.alt=words().views[i];
  }
  function theme(){
    document.documentElement.dataset.theme=currentTheme;
    themeBtn.setAttribute('aria-label',words()[currentTheme==='dark'?'light':'dark']);
  }
  themeBtn.onclick=()=>{
    currentTheme=currentTheme==='dark'?'light':'dark';
    localStorage.setItem('starlight_universe_theme',currentTheme);theme();
  };
  function soundLabels(){
    [$('#sound'),...all('.listen')].forEach(b=>{
      b.classList.toggle('playing',state.playing);
      b.setAttribute('aria-pressed',state.playing);
      const label=state.playing?words().pause:(b.id?words().sound:words().play);
      b.setAttribute('aria-label',label);
      (b.id?$('#soundText'):b).textContent=label;
    });
  }
  function language(){
    document.documentElement.lang=lang==='zh'?'zh-CN':'en';
    document.title=words().title;
    all('[data-t]').forEach(el=>el.textContent=words()[el.dataset.t]);
    const heading=$('h1');
    const lines=words().intro.split('\n').map(text=>{
      const span=document.createElement('span');
      span.textContent=text;
      return span;
    });
    heading.replaceChildren(lines[0],lang==='en'?' ':'',lines[1]);
    state.refreshText?.();
    all('[data-label]').forEach(el=>el.setAttribute('aria-label',words()[el.dataset.label]));
    $('#lang').textContent=lang==='zh'?'EN':'中文';
    nav.forEach((b,i)=>b.textContent=words().scenes[i]);
    tabs.forEach((b,i)=>b.textContent=words().tabs[i]);
    showView(view);theme();soundLabels();labelChoices();compose(!sequence.length);
  }
  $('#lang').onclick=()=>{
    lang=lang==='zh'?'en':'zh';localStorage.setItem('starlight_lang',lang);language();
  };
  function compose(regenerate=true){
    const weights=state.positions.map(p=>Math.exp(-4*Math.hypot(...p)));
    const sum=weights.reduce((a,b)=>a+b);
    const free=weights.map((_,i)=>i).filter(i=>!state.locks[i]);
    planets.forEach((b,i)=>{
      const text=words().names[i]+' · '+(state.locks[i]?words().locked:Math.round(weights[i]/sum*100)+'%');
      b.setAttribute('aria-label',state.scene===0?words().try:text);
      b.querySelector('span').textContent=state.scene===1?text:'';
      b.querySelector('b').textContent=state.scene===1?(state.locks[i]?'✦':'∿'):'';
    });
    if(!regenerate)return;
    const initial=sequence.length===0;
    const opening=[1,0,2,3,1,2,0,3,1,3,2,0,1,0,2,3];
    steps.forEach((bar,i)=>{
      if(state.locks[sequence[i]] || !free.length)return;
      let r=Math.random()*free.reduce((a,k)=>a+weights[k],0);
      const lane=initial?opening[i]:state.routing===1?free[i%free.length]:state.routing===2?free[Math.floor(Math.random()*free.length)]:
        free.find(k=>(r-=weights[k])<=0)??free[0];
      sequence[i]=lane;slices[i]=initial?Math.floor(i/4):Math.floor(Math.random()*4);
      bar.style.setProperty('--tone',state.colors[lane]);
    });
  }
  // Schedule from the audio clock so camera rendering does not shift the beat.
  function tick(token){
    if(token!==playbackId||!state.playing)return;
    const now=audioCtx.currentTime;
    if(nextTime<now)nextTime=now+.008;
    // Background tabs can have their timers batched. Queue enough beats to bridge a batch.
    const horizon=document.hidden?1.6:.09;
    while(nextTime<now+horizon){
      const index=step,lane=sequence[index],duration=[2/3,1/3,1/6,2/9][state.rate];
      sample(lane,slices[index],nextTime,duration);
      setTimeout(()=>{
        if(token!==playbackId)return;
        state.power[lane]=1;
        steps.forEach((b,i)=>b.classList.toggle('on',i===index));
      },(nextTime-now)*1000);
      step=(step+1)%16;
      nextTime+=duration;
    }
    timer=setTimeout(()=>tick(token),24);
  }
  async function play(flag,ringOut=false){
    if(flag===state.playing)return;
    const token=++playbackId;
    state.playing=flag;clearTimeout(timer);soundLabels();
    if(!flag){
      steps.forEach(b=>b.classList.remove('on'));
      if(ringOut&&state.transition==='xfade'&&audioCtx){
        for(const voice of voices){
          if(voice.scheduledAt>audioCtx.currentTime)voice.stop();
        }
      }else silence();
      return;
    }
    try{
      await readyAudio();
      if(token!==playbackId)return;
      openBus();nextTime=audioCtx.currentTime+.02;tick(token);
    }catch{if(token===playbackId)audioError()}
  }
  function shuffle(){
    compose();step=0;state.power.fill(.84);
    if(!state.playing)play(true);
  }
  $('#shuffle').onclick=$('#sun').onclick=shuffle;
  all('.listen,#sound').forEach(b=>b.onclick=()=>play(!state.playing,true));
  document.addEventListener('visibilitychange',()=>{
    if(!state.playing||!bank||audioCtx.state!=='running')return;
    clearTimeout(timer);
    tick(playbackId);
  });
  // One continuous coordinate along the flight path. Wheel input never snaps.
  let target=0, automatic=null, initialized=false;
  const track=$('nav');
  function go(index,save=true){
    const i=(index+paths.length)%paths.length;
    if(!initialized||prefersReducedMotion){
      initialized=true;
      state.distance=i;
      automatic=null;
    }else{
      const span=Math.abs(i-state.distance);
      automatic={start:performance.now(),from:state.distance,duration:Math.min(3500,900+span*730)};
    }
    target=i;
    select(i,save);
  }
  function select(i,save){
    const restoreFocus=document.activeElement.closest('section,#space,#preview');
    state.scene=i;
    document.body.dataset.scene=i;
    panels.forEach((el,k)=>el.inert=k!==i);
    nav.forEach((b,k)=>{if(i===k)b.setAttribute('aria-current','step');else b.removeAttribute('aria-current')});
    $('#preview').inert=i!==3;
    $('#sun').hidden=i!==1&&i!==2;
    planets.forEach((b,k)=>{b.inert=i>=3 || (i===0&&k!==0)});
    compose(false);
    if(restoreFocus)nav[i].focus({preventScroll:true});
    if(save&&location.hash!=='#'+paths[i])history.pushState(null,'','#'+paths[i]);
  }
  window.addEventListener('wheel',e=>{
    if(e.ctrlKey||e.metaKey||dialog.open||!e.deltaY||Math.abs(e.deltaX)>Math.abs(e.deltaY))return;
    e.preventDefault();
    if(automatic){target=state.distance;automatic=null}
    const pixels=e.deltaY*(e.deltaMode===1?18:e.deltaMode===2?innerHeight:1);
    const step=Math.max(720,Math.min(1050,innerHeight));
    target=Math.max(0,Math.min(paths.length-1,target+pixels/step));
  },{passive:false});

  state.advance=(now,dt)=>{
    if(automatic){
      const t=Math.max(0,Math.min(1,(now-automatic.start)/automatic.duration));
      state.distance=automatic.from+(target-automatic.from)*t;
      if(t===1)automatic=null;
    }else{
      // Short, frame-rate independent damping, without momentum or a timer.
      state.distance+=(target-state.distance)*(1-Math.exp(-dt*21));
      if(Math.abs(target-state.distance)<.0002)state.distance=target;
      const nearest=Math.round(state.distance);
      if(nearest!==state.scene){
        select(nearest,false);
        history.replaceState(null,'','#'+paths[nearest]);
      }
    }
    const pos=prefersReducedMotion?state.scene:state.distance;
    const gap=Math.abs(pos-state.scene);
    const traveling=gap>.18;
    // Drive the interface's approach with the same distance as the planets.
    const depth=Math.min(1,Math.max(0,(Math.abs(pos-3)-.035)/.32));
    const preview=$('#preview');
    preview.style.setProperty('--depth',depth);
    preview.style.setProperty('--turn',pos<3?'-22deg':'22deg');
    document.body.classList.toggle('flying',traveling);
    track.style.setProperty('--cursor',(10+pos*20)+'%');
    track.style.setProperty('--trail',Math.min(1,gap*7));
    return pos;
  };
  const fromUrl=()=>go(Math.max(0,paths.indexOf(location.hash.slice(1))),false);
  window.addEventListener('popstate',fromUrl);
  all('[data-go]').forEach(b=>b.onclick=()=>go(+b.dataset.go));
  $('#start').onclick=()=>{go(1);play(true)};
  const stepTo=dir=>go(automatic?state.scene+dir:dir>0?Math.floor(state.distance+.025)+1:Math.ceil(state.distance-.025)-1);
  $('#prev').onclick=()=>stepTo(-1);
  $('#next').onclick=()=>stepTo(1);
  const dialog=$('dialog');
  $('#preview').onclick=()=>{
    dialog.querySelector('img').src=$('#preview img').src;
    dialog.querySelector('img').alt=words().views[view];
    dialog.showModal();
  };
  dialog.onclick=()=>dialog.close();
  document.addEventListener('keydown',e=>{
    if(dialog.open||e.altKey||e.ctrlKey||e.metaKey)return;
    if(['ArrowLeft','ArrowRight'].includes(e.key)){
      const dir=e.key==='ArrowRight'?1:-1;
      if(tabs.includes(e.target)){const k=(view+dir+6)%6;showView(k);tabs[k].focus()}
      else stepTo(dir);
    }
  });
  let swipe;
  document.addEventListener('touchstart',e=>{
    swipe=e.touches.length===1&&!dialog.open&&!e.target.closest('.planet,a')?e.touches[0]:null;
  },{passive:true});
  document.addEventListener('touchend',e=>{
    if(!swipe)return;
    const dx=e.changedTouches[0].clientX-swipe.clientX,dy=e.changedTouches[0].clientY-swipe.clientY;
    if(Math.abs(dx)>50&&Math.abs(dx)>Math.abs(dy)*1.5)stepTo(-Math.sign(dx));
    swipe=null;
  });
  function movePlanet(i,x,y){
    state.positions[i]=[x,y];
    if(state.routing!==0){state.routing=0;labelChoices()}
    compose();
  }
  planets.forEach((b,i)=>{
    b.innerHTML='<b></b><span></span>';
    b.style.setProperty('--color',state.colors[i]);
    let drag, moved=false;
    b.onpointerdown=e=>{
      moved=false;
      if(state.scene!==1||state.locks[i])return;
      drag=[e.clientX,e.clientY,...state.positions[i],...state.plane(e.clientX,e.clientY)];
      b.setPointerCapture(e.pointerId);
    };
    b.onpointermove=e=>{
      if(!drag)return;
      const [u,v]=state.plane(e.clientX,e.clientY);
      const dx=e.clientX-drag[0],dy=e.clientY-drag[1];
      if(Math.hypot(dx,dy)<4)return;
      moved=true;
      let x=drag[2]+u-drag[4],y=drag[3]+v-drag[5];
      const len=Math.hypot(x,y)||.01;
      const radius=Math.min(.82,Math.max(.29,len));
      x*=radius/len;y*=radius/len;
      if(Math.abs(y)>.72||state.positions.some(([a,c],j)=>i!==j&&Math.hypot(x-a,y-c)<.38))return;
      movePlanet(i,x,y);
    };
    b.onlostpointercapture=()=>drag=null;
    b.onkeydown=e=>{
      if(state.scene!==1||state.locks[i]||!e.key.startsWith('Arrow'))return;
      e.stopPropagation();e.preventDefault();
      const [x,y]=state.positions[i],r=Math.hypot(x,y);
      const delta=['ArrowUp','ArrowRight'].includes(e.key)?-.06:.06;
      const k=Math.max(.29,Math.min(.82,r+delta))/r;
      if(Math.abs(y*k)<=.72){movePlanet(i,x*k,y*k)}
    };
    b.onclick=()=>{
      if(state.scene===0){$('#start').click();return}
      if(moved)return;
      state.power[i]=1;audition(i);
    };
    b.ondblclick=()=>{if(state.scene===1){state.locks[i]=!state.locks[i];compose(false)}};
  });
  language();fromUrl();window.startUniverse(state,prefersReducedMotion);
})();
