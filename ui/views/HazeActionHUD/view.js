const crosshair = document.getElementById('crosshair');
const reticle = crosshair.querySelector('.reticle');
let reticlePadding = 160; // Keep the original viewport until the gap exceeds 150 pixels.
const reticleColors = ['rgba(255,255,255,.94)', 'rgba(255,51,51,.94)', 'rgba(51,255,51,.94)', 'rgba(0,255,255,.94)', 'rgba(255,255,0,.94)'];
const reticleGroups = Array.from(crosshair.querySelectorAll('.reticle > g'), group => ({
    marks: Array.from(group.querySelectorAll('[data-shift]'), node => {
        const [x, y] = node.getAttribute('data-shift').split(',').map(Number);
        const [anchorX, anchorY] = node.getAttribute('data-anchor').split(',').map(Number);
        return {node, x, y, anchorX, anchorY};
    }),
    rings: Array.from(group.querySelectorAll('[data-radius]'), node => ({node, radius: Number(node.getAttribute('data-radius'))})),
    gap: 0,
    scale: 1,
}));
let reticleScale = 1;
let reticleGap = 0;
let reticleColor = 0;

function setReticleStyle(style) {
    const key = String(style);
    if (crosshair.dataset.style !== key) crosshair.dataset.style = key;
    const spread = reticleGap > 0 ? '1' : '0';
    if (crosshair.dataset.spread !== spread) crosshair.dataset.spread = spread;
    const split = reticleGap > 0 || reticleScale !== 1 ? '1' : '0';
    if (crosshair.dataset.split !== split) crosshair.dataset.split = split;

    const geometry = reticleGroups[style];
    if (geometry.gap === reticleGap && geometry.scale === reticleScale) return;
    // Undo scaling at each inner endpoint and convert the gap from CSS pixels.
    const inverseScale = 1 / reticleScale;
    const correction = inverseScale - 1;
    const offset = reticleGap * inverseScale;
    for (const {node, x, y, anchorX, anchorY} of geometry.marks) {
        const dx = (anchorX - 11) * correction + x * offset;
        const dy = (anchorY - 11) * correction + y * offset;
        if (dx === 0 && dy === 0) node.removeAttribute('transform');
        else node.setAttribute('transform', `translate(${dx} ${dy})`);
    }
    for (const {node, radius} of geometry.rings) {
        const guide = style === 1; // This ring indicates spread around the dot.
        node.setAttribute('r', String((guide ? radius * inverseScale : radius) + offset));
        if (guide && geometry.scale !== reticleScale) node.style.strokeWidth = String(inverseScale);
    }
    geometry.gap = reticleGap;
    geometry.scale = reticleScale;
}

window.hazeSetCrosshairStyle = function (raw) {
    const style = Number(raw);
    if (Number.isInteger(style) && style >= 0 && style < reticleGroups.length) setReticleStyle(style);
};
window.hazeSetCrosshairAppearance = function (raw) {
    let d;
    try { d = typeof raw === 'string' ? JSON.parse(raw) : raw; }
    catch (_) { return; }
    if (!d || typeof d !== 'object') return;
    const style = Number(d.style), scale = Number(d.scale);
    if (!Number.isInteger(style) || style < 0 || style >= reticleGroups.length || !Number.isFinite(scale)) return;
    const color = d.color === undefined ? 0 : Number(d.color);
    if (Number.isInteger(color) && color >= 0 && color < reticleColors.length && color !== reticleColor) {
        reticleColor = color;
        crosshair.style.setProperty('--reticle-color', reticleColors[color]);
    }
    const cleanScale = Math.max(.5, Math.min(10, scale));
    reticleGap = Number.isFinite(d.gap) ? Math.max(0, Math.min(300, d.gap)) : 0;
    const paddingPixels = reticleGap > 150 ? 310 : 160;
    if (cleanScale !== reticleScale || paddingPixels !== reticlePadding) {
        reticleScale = cleanScale;
        reticlePadding = paddingPixels;
        const padding = reticlePadding / reticleScale;
        const extent = 22 + 2 * padding;
        reticle.setAttribute('viewBox', `${-padding} ${-padding} ${extent} ${extent}`);
        crosshair.style.setProperty('--reticle-size', `${22 * reticleScale + 2 * reticlePadding}px`);
    }
    setReticleStyle(style);
};

const action = document.getElementById('action'), fill = document.getElementById('action-fill');
let actionScale = 1;
let actionProgress = 0;
window.hazeActionUpdate = function (raw) {
    let d;
    try { d = typeof raw === 'string' ? JSON.parse(raw) : raw; }
    catch (_) { return; }
    if (!d || typeof d !== 'object') return;
    const style = Number(d.action), progress = Number(d.progress), scale = Number(d.scale);
    if (!Number.isInteger(style) || style < 0 || style > 3 || !Number.isFinite(progress) || !Number.isFinite(scale)) return;
    if (action.hidden !== (style === 0)) action.hidden = style === 0;
    const key = String(style);
    if (action.dataset.style !== key) action.dataset.style = key;
    const cleanScale = Math.max(.5, Math.min(2, scale));
    if (cleanScale !== actionScale) {
        actionScale = cleanScale;
        action.style.setProperty('--action-scale', String(actionScale));
    }
    const cleanProgress = Math.max(0, Math.min(1000, progress));
    if (cleanProgress !== actionProgress) {
        actionProgress = cleanProgress;
        fill.style.strokeDashoffset = String(1000 - actionProgress);
    }
    if (crosshair.hidden !== (d.reticle !== true)) crosshair.hidden = d.reticle !== true;
    window.hazeSetCrosshairAppearance({style: d.style, scale: d.reticleScale, color: d.color, gap: d.gap});
};
crosshair.hidden = true;
