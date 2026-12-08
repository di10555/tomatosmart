export const rackId = 'AQUA-P4C6';
export const timedMode = 5;

export const pages = [
  { id: 'aquaponics', name: '总览', icon: 'home-5-line' },
  { id: 'environment', name: '环境监测', icon: 'water-percent-line' },
  { id: 'control', name: '设备控制', icon: 'equalizer-2-line' },
  { id: 'camera', name: '影像识别', icon: 'focus-3-line' },
  { id: 'assistant', name: '知识问答', icon: 'chat-3-line' },
];

export const actions = {
  A: '启动双泵循环', S: '全部停泵', L: '提升一次', R: '回流一次', X: '复位故障',
  O: '启动增氧循环', B: '停止增氧', N: '开启四色补光', F: '关闭补光',
};

export const faults = {
  3: '下层水位过低', 4: '液位信号异常', 5: '泵运行超时', 6: '水位未按预期变化', 9: '主板配置错误',
};

export const cameraStates = {
  disabled: '主板未启用 USB 摄像头', config_error: '摄像头上传地址或密钥需要核对',
  psram_error: '主板未检测到 PSRAM', usb_error: 'USB 摄像头驱动异常',
  waiting_camera: '主板正在识别 USB 摄像头', waiting_wifi: '主板正在等待 Wi-Fi',
  waiting_frame: '正在等待一张完整抓拍', upload_error: '照片上传链路未就绪，请核对服务端地址和串口日志',
};

export function readPage() {
  const hash = window.location.hash.slice(1).replace(/^\//, '');
  if (hash === 'maturity') return 'camera';
  if (hash === 'iot') return 'control';
  return pages.some(page => page.id === hash) ? hash : 'aquaponics';
}

export function dateTime(value, short = false) {
  if (!value) return '—';
  return new Intl.DateTimeFormat('zh-CN', {
    ...(short ? {} : { month: '2-digit', day: '2-digit' }),
    hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false,
  }).format(new Date(value));
}

export function reading(value, digits = 0) {
  return Number.isFinite(value) ? value.toFixed(digits) : '—';
}

export function levelCaption(sample, value) {
  if (!Number.isFinite(value)) return '暂无有效液位';
  if (sample.mode !== timedMode) return '传感器液位';
  return value === 0 ? '估算液位 · 处于零点' : '估算液位';
}

export function statusText(on, online) {
  return online ? on ? '运行中' : '已停止' : '状态未知';
}
