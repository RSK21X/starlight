// Camera, star field and pointer targets share the same projection.
window.startUniverse = function(state,reduced){
  const space=document.querySelector('#space'),canvas=document.querySelector('#matter');
  const buttons=[...space.querySelectorAll('.planet')];
  const sky=document.querySelector('#sky').getContext('2d'), dust=document.querySelector('#dust').getContext('2d');
  const T=window.StarlightThree;
  const PI=Math.PI,TAU=2*PI;
  const camera=new T.PerspectiveCamera(45,1,.015,90);
  const view=new T.Matrix4(), origin=new T.Vector3(), probe=new T.Vector3();
  const meshes=[];
  let renderer,scene;
  if(canvas.getContext('webgl2',{alpha:true,premultipliedAlpha:false})){
    renderer=new T.WebGLRenderer({canvas,alpha:true,premultipliedAlpha:false});
    scene=new T.Scene();
    const sphere=new T.SphereGeometry(1,96,64);
    for(let i=0;i<4;i++){
      const material=new T.ShaderMaterial({
      uniforms:{lane:{value:i},time:{value:0},home:{value:1},lightPos:{value:new T.Vector2()}},
      vertexShader:`
      varying vec3 normalV,localP,eye;
      void main(){
        vec4 p=modelViewMatrix*vec4(position,1.);
        normalV=normalMatrix*normal;
        localP=position;
        eye=-p.xyz;
        gl_Position=projectionMatrix*p;
      }`,
      fragmentShader:`
      varying vec3 normalV,localP,eye;
      uniform int lane;
      uniform float time,home;
      uniform vec2 lightPos;
      float hash(vec2 p){
        vec3 a=fract(p.xyx*.1031);
        a+=dot(a,a.yzx+33.33);
        return fract((a.x+a.y)*a.z);
      }
      float noise(vec2 p){
        vec2 a=floor(p),b=fract(p);
        b=b*b*(3.-2.*b);
        return mix(mix(hash(a),hash(a+vec2(1.,0.)),b.x),
          mix(hash(a+vec2(0.,1.)),hash(a+1.),b.x),b.y);
      }
      float cloud(vec2 p){
        float value=0.,gain=.52;
        for(int j=0;j<6;j++){
          value+=noise(p)*gain;
          p=mat2(1.6,-1.27,1.27,1.6)*p+3.8;
          gain*=.5;
        }
        return value;
      }
      void main(){
        vec3 tint[4]=vec3[4](vec3(1.,.55,.23),vec3(.24,.86,.58),vec3(.64,.5,1.),vec3(1.,.41,.49));
        vec3 n=normalize(normalV),base=tint[lane];
        vec2 uv=mat2(.87,.49,-.49,.87)*localP.xy*(1.25-.37*localP.z);
        uv.x+=time*.035;
        float flow=cloud(uv*2.2+vec2(.03*time,0.));
        float bands=cloud(vec2(uv.x*2.3,uv.y*5.5)+flow*3.);
        float fine=cloud(vec2(uv.x*5.,uv.y*18.)+bands*4.+flow*3.);
        float y=uv.y+.75*(bands-.5)+.24*(fine-.5);
        vec3 gas=mix(vec3(.44,.34,.73),vec3(.98,.51,.47),smoothstep(-.73,-.14,y));
        gas=mix(gas,vec3(1.,.78,.45),smoothstep(-.23,.12,y));
        gas=mix(gas,vec3(.32,.81,.64),smoothstep(.12,.42,y));
        gas=mix(gas,vec3(.10,.43,.38),smoothstep(.5,1.,y));
        gas=mix(gas,vec3(1.,.92,.78),smoothstep(.51,.78,fine)*.76);
        vec3 color=mix(base,gas,home);
        vec3 L=normalize(vec3(-.67+lightPos.x*.25,.72+lightPos.y*.3,.24));
        float diffuse=clamp(.5+.51*dot(n,L),0.,1.);
        float rim=1.-clamp(dot(n,normalize(eye)),0.,1.);
        float spec=pow(max(0.,dot(n,normalize(L+vec3(0.,0.,1.)))),28.);
        color*=.28+.94*diffuse+.42*(fine-.5)+.22*(bands-.5);
        color+=vec3(.035,.07,.104)*(1.-diffuse)+vec3(.29,.32,.26)*spec;
        color+=vec3(.46,.52,.44)*pow(rim,2.8)+vec3(.75,.64,.34)*pow(rim,7.);
        color+=vec3(.37,.18,.23)*pow(max(0.,dot(n,normalize(vec3(.55,-.8,.15)))),7.);
        color+=(hash(gl_FragCoord.xy)-.5)*.062;
        gl_FragColor=vec4(color,1.);
      }`
    });
      const mesh=new T.Mesh(sphere,material);
      scene.add(mesh);meshes.push(mesh);
    }
  }else space.classList.add('fallback');

  // Nearby grains cross the lens faster than the distant stars.
  const stars=Array.from({length:9500},(_,i)=>{
    const a=Math.random()*TAU,h=Math.random()*2-1,d=i<2300?1.15+Math.random()*5:8+Math.random()*36;
    const r=d*Math.sqrt(1-h*h);
    return {x:r*Math.cos(a),y:h*d,z:r*Math.sin(a),size:Math.random(),phase:a,prev:null};
  });
  const grit=Array.from({length:2200},()=>[Math.random()*TAU,Math.random(),Math.random()]);
  let width,height,cx,cy,unit,light=false,last=0,time=0,px=0,py=0,mx=0,my=0;
  function resize(){
    width=innerWidth;height=innerHeight;
    const ratio=Math.min(1.5,devicePixelRatio,2100/width);
    for(const ctx of [sky,dust]){
      ctx.canvas.width=width*ratio;ctx.canvas.height=height*ratio;
      ctx.setTransform(ratio,0,0,ratio,0,0);
    }
    if(renderer){renderer.setPixelRatio(ratio);renderer.setSize(width,height,false)}
  }
  resize();addEventListener('resize',resize);
  addEventListener('pointermove',e=>{
    if(reduced)return;
    mx=2*e.clientX/width-1;my=1-2*e.clientY/height;
  });
  function bloom(ctx,x,y,r,color){
    const g=ctx.createRadialGradient(x,y,0,x,y,r);
    g.addColorStop(0,color);g.addColorStop(1,color.slice(0,7)+'00');
    ctx.fillStyle=g;ctx.fillRect(x-r,y-r,2*r,2*r);
  }
  function flare(ctx,x,y,r){
    bloom(ctx,x,y,r*2.6,light?'#ffdf9488':'#ffdca978');
    ctx.beginPath();ctx.moveTo(x,y-r);
    for(let j=0;j<4;j++){
      const a=j*PI/2;
      ctx.quadraticCurveTo(x,y,x+r*Math.cos(a),y+r*Math.sin(a));
    }
    ctx.fillStyle=light?'#fffce6':'#fff6d9';ctx.fill();
  }
  const mix=(a,b,t)=>a+(b-a)*t;
  const clamp=t=>Math.min(1,Math.max(0,t));
  const smooth=t=>clamp(t)**2*(3-2*clamp(t));
  const azimuth=[-1.25,0,1.62,3.15,4.13];
  function pose(k){
    const compact=matchMedia('(orientation:portrait),(max-width:650px) and (min-height:560px)').matches;
    const [x,y,size]=compact?
      [[.5,.30,.48],[.5,.30,.48],[.5,.26,.38],[.5,.26,.38],[.5,.29,.45]][k]:
      [[.70,.48,.83],[.50,.45,.99],[.305,.47,1.01],[.50,.46,.92],[.50,.31,.88]][k];
    const diameter=Math.min(height*size,width*(compact?1:[.57,.74,.60,.62,.72][k]));
    // Distances in orbital radii, angles in radians.
    return [x*width,y*height,diameter/2.32,[3.28,3.12,3.23,2.5,4.85][k],
      azimuth[k],[.285,1.02,1.45,.19,.32][k],[-.39,0,.07,-.14,.025][k],k===0?1:0,k===3?1:0];
  }
  function worlds(k){
    if(k===0)return [[0,0,0,.65],[-.8,.32,-.31,.034],[.42,.44,.63,.045],[.74,-.54,.24,.033]];
    if(k===1)return state.positions.map(([x,y])=>[x,0,-y,.141]);
    return buttons.map((_,i)=>{
      const a=i*1.67+time*(.23-i*.038),r=.36+i*.17;
      return [r*Math.cos(a),0,r*Math.sin(a),k===2?.099:.057-i*.005];
    });
  }
  let cam,current,progress;
  const sun=document.querySelector('#sun');
  // Intersect the pointer ray with the orbital plane instead of scaling screen pixels.
  state.plane=(x,y)=>{
    probe.set(2*x/width-1,1-2*y/height,.5).unproject(camera).sub(camera.position);
    const f=-camera.position.y/probe.y;
    return [camera.position.x+probe.x*f,-camera.position.z-probe.z*f];
  };
  function project(x,y,z){
    const m=view.elements;
    const d=m[3]*x+m[7]*y+m[11]*z+m[15];
    if(d<.05)return null;
    return [(1+(m[0]*x+m[4]*y+m[8]*z+m[12])/d)*width/2,
      (1-(m[1]*x+m[5]*y+m[9]*z+m[13])/d)*height/2,d];
  }
  // Each type plane has a signed lateral path, a lens crossing and a vertical offset.
  // Its resting position stays in the responsive DOM, so controls retain real hit targets.
  const textPaths=[
    [[-1,.335,-.18],[-1,.46,-.09],[1,.525,-.025],[-1,.401,.05],[1,.415,.14]],
    [[-1,.32,-.08],[-1,.48,-.1],[-1,.395,.055],[1,.43,.08]],
    [[1,.335,-.15],[1,.49,-.085],[1,.41,.03],[-1,.34,.05],[-1,.39,.09],[1,.37,.18]],
    [[1,.34,-.15],[1,.49,-.08],[1,.405,.03],[-1,.44,-.02],[1,.38,.095]],
    [[-1,.335,-.16],[1,.49,-.07],[-1,.41,.03],[1,.39,.14]]
  ];
  let textLayers;
  state.refreshText=()=>{
    textLayers=[...document.querySelectorAll('main section')].map((panel,index)=>{
      const items=panel.querySelectorAll(':scope > :not(h1), :scope > h1 > span');
      return Array.from(items,(el,i)=>({el,path:textPaths[index][i],hidden:false}));
    });
  };
  state.refreshText();
  document.querySelector('main').classList.add('has-depth');
  function projectText(distance,focal,bank){
    for(let k=0;k<textLayers.length;k++){
      const offset=distance-k;
      for(const layer of textLayers[k]){
        const {el,path:[side,crossing,rise]}=layer;
        const outgoing=offset>=0;
        const t=clamp((Math.abs(offset)-.055)/(outgoing?crossing-.037:.445));
        const alpha=1-smooth((t-(outgoing?.54:.30))/(outgoing?.4:.68));
        if(alpha<.002){
          if(!layer.hidden)el.style.visibility='hidden';
          layer.hidden=true;
          continue;
        }
        layer.hidden=false;
        el.style.visibility='visible';
        if(reduced||t===0){
          el.style.removeProperty('transform');
          el.style.removeProperty('opacity');
          el.style.removeProperty('filter');
          continue;
        }
        // Use the same focal length and bank as the orbital camera. Distance
        // determines every transform, including the return trip and pauses.
        const travel=t*t*(1.6-.6*t);
        const z=outgoing?travel*.91:-travel*2.35;
        const direction=outgoing?1:-1;
        const x=side*width*travel*(outgoing?.56*(.33+.67*t):-.26);
        const y=height*rise*travel*(outgoing?1:.72);
        const yaw=-side*direction*travel*26;
        const tilt=direction*bank*travel*20;
        const blur=outgoing?Math.max(0,t-.63)*6:t*t*3;
        const center=el.id==='tabs'&&width>650&&width>height?'translateY(-50%) ':'';
        el.style.transform=center+'perspective('+focal+'px) translate3d('+x+'px,'+y+'px,'+(z*focal)+'px) rotateZ('+tilt+'deg) rotateY('+yaw+'deg)';
        el.style.opacity=alpha;
        el.style.filter=blur>.04?'blur('+blur+'px)':'none';
      }
    }
  }
  function fly(now,dt){
    const distance=state.advance(now,dt);
    const segment=Math.min(3,Math.floor(distance));
    const from=pose(segment),target=pose(segment+1);
    const source=worlds(segment);
    progress=distance-segment;
    const ease=smooth(progress),rush=Math.sin(PI*ease);
    cam=target.map((v,i)=>mix(from[i],v,ease));
    const [x,y,u,d,yaw,elevation,roll,home]=cam;
    // Dive inside the belt, bank past the star, then brake into the next orbit.
    const radius=mix(d,1.14-.21*smooth(home*3),rush**2);
    const pitch=mix(elevation,.19,rush**2)+.016*py;
    const az=yaw+px*.029+.028*Math.sin(time*.21);
    cx=x+Math.min(width*.30,u*1.45)*rush**2;
    cy=y-height*.09*rush;
    unit=u;
    camera.position.setFromSphericalCoords(radius,PI/2-pitch,az);
    camera.lookAt(origin);
    camera.rotateZ(roll+.28*rush);
    const focal=u*3.16;
    projectText(distance,focal,rush);
    camera.fov=360/PI*Math.atan(height/(2*focal));
    camera.setViewOffset(width,height,width/2-cx,height/2-cy,width,height);
    camera.updateMatrixWorld();
    view.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse);
    const morph=from[7]>target[7]?smooth((progress-.35)/.59):target[7]>from[7]?smooth((progress-.06)/.59):ease;
    current=worlds(segment+1).map((p,i)=>p.map((v,j)=>mix(source[i][j],v,morph)));
    const blend=mix(from[7],target[7],morph);
    return {rush,focal,radius,home:blend};
  }
  function starfield(rush){
    sky.fillStyle=sky.strokeStyle=light?'#365944':'#fff6d9';
    for(const s of stars){
      if(width<650&&s.phase>2.5)continue;
      const point=project(s.x,s.y,s.z),prev=s.prev;
      s.prev=point;
      if(!point)continue;
      const [x,y,d]=point;
      if(x<0||x>width||y<0||y>height)continue;
      const r=(.45+s.size*1.16)*Math.min(2.7,.81+1.1/d);
      sky.globalAlpha=(light?.46:.88)*(.59+.33*Math.sin(time*.8+s.phase))*clamp(d*2);
      if(rush>.05&&prev&&Math.hypot(x-prev[0],y-prev[1])>1.6){
        const dx=x-prev[0],dy=y-prev[1],f=Math.min(.54,58/Math.max(1,Math.hypot(dx,dy)));
        sky.lineWidth=r*.76;sky.beginPath();sky.moveTo(x,y);sky.lineTo(x-dx*f,y-dy*f);sky.stroke();
      }else if(s.size>.987)flare(sky,x,y,3.2*r);
      else sky.fillRect(x,y,r,r);
    }
    sky.globalAlpha=1;
  }
  function orbit(home,radius,rush){
    const zoom=3.16/radius,fade=1-cam[8]*.68;
    bloom(sky,cx,cy,unit*1.2*zoom,light?'#fff9d8a0':'#d9fdad49');
    for(let i=0;i<4;i++){
      const r=mix(.36+.17*i,[.79,.97,1.005,1.134][i],home);
      let prev=null;
      for(let j=0;j<=160;j++){
        const a=TAU*j/160,p=project(Math.cos(a)*r,0,Math.sin(a)*r);
        if(p&&prev){
          const c=home>.05&&p[2]<radius?dust:sky;
          c.strokeStyle=light?'#395642':'#ffefd2';c.globalAlpha=(i===1?.52:.31)*fade;
          c.lineWidth=i===1?1:.7;c.beginPath();c.moveTo(prev[0],prev[1]);c.lineTo(p[0],p[1]);c.stroke();
        }
        prev=p;
      }
    }
    for(const [a,s,h] of grit){
      const angle=a+time*.033,r=mix(.77+(s-.5)*.62,.96+(s-.5)*.16*h,home);
      const p=project(Math.cos(angle)*r,(s-.5)*.02,Math.sin(angle)*r);
      if(!p)continue;
      const c=home>.05&&p[2]<radius?dust:sky;
      c.fillStyle=light?'#705738':'#ffe7bd';c.globalAlpha=(.46+.4*home)*h*fade;
      const size=h*Math.min(5,1+2.5/p[2]);
      c.fillRect(p[0],p[1],size,size);
    }
    sky.globalAlpha=dust.globalAlpha=1;
    if(home>.01){
      dust.globalAlpha=home;
      for(const a of [1.02,2.6]){
        const angle=a-cam[4]+time*.016;
        const p=project(.97*Math.cos(angle),0,.97*Math.sin(angle));
        if(p)flare(dust,p[0],p[1],unit*.035);
      }
      dust.globalAlpha=1;
    }
    if(home<1){
      sky.globalAlpha=1-home;
      bloom(sky,cx,cy,unit*zoom*.48,'#ffbc52ce');
      flare(sky,cx,cy,unit*zoom*(.096+.06*rush));
      sky.globalAlpha=1;
    }
  }
  function draw(now){
    requestAnimationFrame(draw);
    if(now-last<15)return;
    const dt=Math.min(.05,(now-last)*.001);last=now;
    if(!reduced)time+=dt;
    light=document.documentElement.dataset.theme==='light';
    px+=(mx-px)*.085;py+=(my-py)*.085;
    sky.clearRect(0,0,width,height);dust.clearRect(0,0,width,height);
    const {rush,focal,radius,home}=fly(now,dt);
    starfield(rush);orbit(home,radius,rush);
    sun.style.cssText='left:'+cx+'px;top:'+cy+'px;width:'+Math.max(42,unit*.23)+'px';
    const inOrbit=Math.abs(state.distance-state.scene)<.18||reduced;
    space.classList.toggle('travel',!inOrbit);
    current.forEach(([x,y,z,r],i)=>{
      state.power[i]*=Math.exp(-5*dt);
      const pulse=state.power[i],b=buttons[i],p=project(x,y,z);
      r*=1+(reduced?0:pulse*.15);
      if(p){
        const size=focal*r/p[2];
        b.style.left=p[0]+'px';b.style.top=p[1]+'px';
        b.style.width=size*2+'px';
        if(pulse>.02&&inOrbit){
          dust.globalAlpha=pulse;dust.strokeStyle=state.colors[i];dust.lineWidth=2;
          dust.beginPath();dust.arc(p[0],p[1],size+unit*(reduced?0:.14*(1-pulse)),0,TAU);dust.stroke();dust.globalAlpha=1;
        }
      }
      if(renderer){
        const mesh=meshes[i],u=mesh.material.uniforms;
        mesh.position.set(x,y,z);mesh.scale.setScalar(r);
        u.time.value=time;u.home.value=home;u.lightPos.value.set(px,py);
      }
    });
    if(renderer)renderer.render(scene,camera);
  }
  requestAnimationFrame(draw);
};
