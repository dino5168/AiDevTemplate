// Three.js × Anime.js 範例
(function () {
  if (typeof THREE === 'undefined' || typeof anime === 'undefined') {
    document.querySelector('.subtitle').textContent =
      '無法載入 Three.js / Anime.js（需要網路連線到 cdnjs）';
    return;
  }

  // ---------- Three.js 場景 ----------
  const canvas = document.getElementById('scene');
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));

  const scene = new THREE.Scene();
  scene.fog = new THREE.Fog(0x0b0e1a, 8, 30);

  const camera = new THREE.PerspectiveCamera(60, 1, 0.1, 100);
  camera.position.set(0, 0, 9);

  scene.add(new THREE.AmbientLight(0x404060, 1));
  const light1 = new THREE.PointLight(0x88aaff, 1.5);
  light1.position.set(5, 5, 5);
  scene.add(light1);
  const light2 = new THREE.PointLight(0xff66aa, 1.2);
  light2.position.set(-5, -3, 4);
  scene.add(light2);

  // 主物體
  const geometries = [
    new THREE.TorusKnotGeometry(1.6, 0.5, 160, 24),
    new THREE.IcosahedronGeometry(2, 1),
    new THREE.TorusGeometry(1.8, 0.6, 32, 100),
    new THREE.BoxGeometry(2.6, 2.6, 2.6),
  ];
  let geoIndex = 0;
  const material = new THREE.MeshStandardMaterial({
    color: 0x6677ff, metalness: 0.4, roughness: 0.3, flatShading: false,
  });
  const mesh = new THREE.Mesh(geometries[0], material);
  mesh.scale.set(0, 0, 0);
  scene.add(mesh);

  // 粒子
  const COUNT = 1500;
  const positions = new Float32Array(COUNT * 3);
  const home = new Float32Array(COUNT * 3);
  for (let i = 0; i < COUNT; i++) {
    const r = 4 + Math.random() * 6;
    const t = Math.random() * Math.PI * 2;
    const p = Math.acos(2 * Math.random() - 1);
    home[i * 3] = r * Math.sin(p) * Math.cos(t);
    home[i * 3 + 1] = r * Math.sin(p) * Math.sin(t);
    home[i * 3 + 2] = r * Math.cos(p);
  }
  positions.set(home);
  const pGeo = new THREE.BufferGeometry();
  pGeo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  const pMat = new THREE.PointsMaterial({ color: 0xaabbff, size: 0.05 });
  const points = new THREE.Points(pGeo, pMat);
  scene.add(points);

  function resize() {
    const w = window.innerWidth, h = window.innerHeight;
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
  }
  window.addEventListener('resize', resize);
  resize();

  // 滑鼠視差
  const mouse = { x: 0, y: 0 };
  window.addEventListener('mousemove', (e) => {
    mouse.x = (e.clientX / window.innerWidth - 0.5) * 2;
    mouse.y = (e.clientY / window.innerHeight - 0.5) * 2;
  });

  // ---------- 動畫迴圈 ----------
  const autoRotate = document.getElementById('autoRotate');
  const fpsEl = document.getElementById('fps');
  const explode = { amount: 0 };
  let frames = 0, last = performance.now();

  function tick(now) {
    if (autoRotate.checked) {
      mesh.rotation.x += 0.004;
      mesh.rotation.y += 0.007;
    }
    points.rotation.y += 0.0008;

    // 爆開：粒子沿徑向往外推
    const k = 1 + explode.amount * 2.5;
    for (let i = 0; i < COUNT * 3; i++) positions[i] = home[i] * k;
    pGeo.attributes.position.needsUpdate = true;

    scene.rotation.y += (mouse.x * 0.3 - scene.rotation.y) * 0.05;
    scene.rotation.x += (mouse.y * 0.2 - scene.rotation.x) * 0.05;

    renderer.render(scene, camera);

    frames++;
    if (now - last >= 1000) {
      fpsEl.textContent = frames + ' fps';
      frames = 0; last = now;
    }
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);

  // ---------- Anime.js：進場動畫 ----------
  const title = document.getElementById('title');
  title.innerHTML = title.textContent
    .split('')
    .map((c) => `<span class="letter">${c}</span>`)
    .join('');

  anime.timeline({ easing: 'easeOutExpo' })
    .add({
      targets: '#title .letter',
      translateY: [-60, 0],
      opacity: [0, 1],
      duration: 900,
      delay: anime.stagger(40),
    })
    .add({
      targets: mesh.scale,            // 直接補間 Three.js 物件屬性
      x: [0, 1], y: [0, 1], z: [0, 1],
      duration: 1400,
      easing: 'easeOutElastic(1, .6)',
    }, '-=600')
    .add({
      targets: '.card',
      translateY: [30, 0],
      opacity: [0, 1],
      duration: 700,
      delay: anime.stagger(120),
    }, '-=1000');

  // ---------- 按鈕 ----------
  const palette = [0x6677ff, 0xff5588, 0x33ddaa, 0xffaa33, 0xaa66ff];
  let colorIndex = 0;

  const actions = {
    spin() {
      anime({
        targets: mesh.rotation,
        y: mesh.rotation.y + Math.PI * 2,
        duration: 1200,
        easing: 'easeInOutCubic',
      });
    },
    color() {
      colorIndex = (colorIndex + 1) % palette.length;
      const target = new THREE.Color(palette[colorIndex]);
      const c = material.color;
      anime({
        targets: c,
        r: target.r, g: target.g, b: target.b,
        duration: 800,
        easing: 'easeInOutQuad',
      });
      pMat.color.copy(target).lerp(new THREE.Color(0xffffff), 0.5);
    },
    explode() {
      anime({
        targets: explode,
        amount: [0, 1],
        duration: 700,
        direction: 'alternate',
        easing: 'easeOutQuad',
      });
    },
    shape() {
      anime.timeline({ easing: 'easeInBack' })
        .add({
          targets: mesh.scale, x: 0, y: 0, z: 0, duration: 400,
          complete() {
            geoIndex = (geoIndex + 1) % geometries.length;
            mesh.geometry = geometries[geoIndex];
          },
        })
        .add({
          targets: mesh.scale, x: 1, y: 1, z: 1, duration: 900,
          easing: 'easeOutElastic(1, .6)',
        });
    },
    camera() {
      anime({
        targets: camera.position,
        z: [9, 5, 9],
        duration: 2000,
        easing: 'easeInOutSine',
      });
    },
  };

  document.querySelectorAll('button[data-action]').forEach((btn) => {
    btn.addEventListener('click', () => {
      actions[btn.dataset.action]();
      anime({
        targets: btn,
        scale: [0.85, 1],
        duration: 500,
        easing: 'easeOutElastic(1, .5)',
      });
    });
  });
})();
