// nexigen-observe — uPlot chart wrapper with ResizeObserver + rAF setSize.
function scaleTokens() {
  const style = getComputedStyle(document.documentElement);
  const scale = Number.parseFloat(style.getPropertyValue("--ui-scale")) || 1;
  const fontPx = Math.max(9, Math.round(11 * scale));
  const pad = Math.max(4, Math.round(8 * scale));
  return {
    scale,
    font: fontPx + "px system-ui, sans-serif",
    labelFont: fontPx + "px system-ui, sans-serif",
    size: Math.max(28, Math.round(44 * scale)),
    lineWidth: Math.max(1, Math.round(scale)),
    pad,
  };
}

function applyTokens(plot) {
  if (!plot) return;
  const tokens = scaleTokens();
  for (const axis of plot.axes || []) {
    if (!axis) continue;
    axis.font = tokens.font;
    axis.labelFont = tokens.labelFont;
    axis.size = tokens.size;
  }
  if (plot.series && plot.series[1]) {
    plot.series[1].width = tokens.lineWidth;
  }
}

export function createChart(container, options = {}) {
  if (!container || typeof window === "undefined" || !window.uPlot) {
    return { destroy() {}, refreshTheme() {}, resize() {} };
  }
  const data = options.data || [[], []];
  const plot = new window.uPlot(
    {
      width: Math.max(1, container.clientWidth),
      height: Math.max(160, container.clientHeight || 240),
      scales: { x: { time: false } },
      series: options.series || [{}, { label: options.label || "value", stroke: "#4da3ff" }],
      axes: options.axes || [{}, {}],
      legend: { show: true },
    },
    data,
    container
  );
  applyTokens(plot);
  let raf = null;
  let lastWidth = 0;
  let lastHeight = 0;
  let destroyed = false;
  function applySize() {
    raf = null;
    if (destroyed) return;
    const rect = container.getBoundingClientRect();
    const width = Math.floor(rect.width);
    const height = Math.floor(rect.height || 240);
    if (width <= 0 || height <= 0) return;
    if (width === lastWidth && height === lastHeight) return;
    lastWidth = width;
    lastHeight = height;
    plot.setSize({ width, height });
  }
  function schedule() {
    if (destroyed || raf !== null) return;
    raf = window.requestAnimationFrame(applySize);
  }
  const observer = new ResizeObserver(schedule);
  observer.observe(container);
  schedule();
  return {
    plot,
    setData(nextData) {
      if (!destroyed) plot.setData(nextData);
    },
    refreshTheme() {
      if (destroyed) return;
      const style = getComputedStyle(document.documentElement);
      const stroke = style.getPropertyValue("--accent").trim() || "#4da3ff";
      if (plot.series[1]) plot.series[1].stroke = stroke;
      applyTokens(plot);
      plot.redraw(false, false);
    },
    resize() { schedule(); },
    destroy() {
      destroyed = true;
      observer.disconnect();
      if (raf !== null) window.cancelAnimationFrame(raf);
      plot.destroy();
    },
  };
}
