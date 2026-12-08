<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue';
import { api } from './api';
import { rackCamera } from './rack-camera';
import RecognitionGallery from './RecognitionGallery.vue';

defineProps({ busy: Boolean });
const emit = defineEmits(['command', 'recognize', 'assistant']);
const status = ref(null);
const error = ref('');
const camera = ref(null);
const records = ref([]);
const recordError = ref('');
const cameraError = ref('');
const previewFailed = ref(false);
const lifetime = new AbortController();
let poll, cameraPoll;
let loading = false;

const commands = [
  ['A', '双泵自动循环'], ['L', '提升一次'], ['R', '回流一次'],
  ['O', '开启增氧'], ['B', '关闭增氧'], ['X', '复位故障'], ['S', '全部停泵'],
];
const lightCommands = [['N', '开启四色补光'], ['F', '关闭补光']];
const commandLabels = Object.fromEntries([...commands, ...lightCommands]);
const circulationLabels = { A: '启动双泵循环', O: '启动增氧循环', B: '停止增氧循环' };
const TIMED_CIRCULATION_MODE = 5;
const modes = { 1:'已停止', 2:'自动循环', 3:'提升一次', 4:'回流一次', [TIMED_CIRCULATION_MODE]:'定时循环' };
const faults = { 0:'无', 3:'下层水位过低', 4:'液位信号异常', 5:'泵运行超时', 6:'水位未按预期变化', 9:'固件配置错误' };
const lightLabels = { disabled: '固件未启用', off: '已关闭', segmented: '四色补光中', error: '主板报告灯带驱动异常' };
const cameraStates = {
  disabled: '固件未启用 USB 摄像头',
  config_error: '主板摄像头上传配置有误',
  psram_error: '主板未检测到 PSRAM，请检查烧录选项',
  usb_error: '主板 USB 主机或摄像头驱动异常',
  waiting_camera: '主板正在查找支持 MJPEG 的 USB 摄像头',
  waiting_wifi: '主板正在等待 Wi-Fi',
  waiting_frame: '主板正在等待完整的 MJPEG 照片',
  upload_error: '照片上传链路未就绪，请核对服务端地址与主板串口的 HTTP 状态',
};
const sample = computed(() => status.value?.online ? status.value.sample : null);
const timedCirculation = computed(() => sample.value?.mode === TIMED_CIRCULATION_MODE);
const level = computed(() => timedCirculation.value || sample.value?.valid ? sample.value : null);
const visibleCommands = computed(() => commands
  .filter(([action]) => timedCirculation.value ? !['L', 'R', 'X'].includes(action) : !['O', 'B'].includes(action) || sample.value?.protocol === 2)
  .map(([action, label]) => [action, timedCirculation.value ? circulationLabels[action] ?? label : label]));
const actuators = computed(() => [
  ['提升泵', 'water-flash-line', sample.value?.pump === 1],
  ['回流泵', 'water-flash-line', sample.value?.pump === 2],
  ['增氧泵', 'bubble-chart-line', sample.value?.air],
]);

async function refresh() {
  if (loading || lifetime.signal.aborted) return;
  loading = true;
  try {
    status.value = await api('/aquaponics/status', undefined, 'GET', {
      signal: AbortSignal.any([lifetime.signal, AbortSignal.timeout(4000)]),
    });
    error.value = '';
  } catch (err) {
    if (lifetime.signal.aborted) return;
    status.value = null;
    error.value = err.message;
  } finally {
    loading = false;
  }
}

function allow(action) {
  return status.value?.allowed_actions?.includes(action) ?? false;
}

function reading(value, unit, digits = 0) {
  return typeof value === 'number' ? (value.toFixed(digits) + (unit ? ' ' + unit : '')) : '—';
}

async function refreshCamera() {
  if (!status.value?.enabled || lifetime.signal.aborted) return;
  try {
    const next = await rackCamera(AbortSignal.any([lifetime.signal, AbortSignal.timeout(2200)]));
    if (camera.value?.image !== next.image || camera.value?.received_at !== next.received_at) {
      previewFailed.value = false;
    }
    camera.value = next;
    cameraError.value = '';
  } catch (err) {
    if (lifetime.signal.aborted) return;
    camera.value = null;
    cameraError.value = err.message;
  }
}

onMounted(() => {
  refresh().then(refreshCamera);
  api('/recognitions?device=AQUA-P4C6', undefined, 'GET', {signal:lifetime.signal})
    .then(result => { records.value = result; })
    .catch(err => { if (!lifetime.signal.aborted) recordError.value = err.message; });
  poll = setInterval(refresh, 1000);
  cameraPoll = setInterval(refreshCamera, 2500);
});
onBeforeUnmount(() => {
  clearInterval(poll);
  clearInterval(cameraPoll);
  lifetime.abort();
});
</script>

<template>
  <section class="rack" aria-label="鱼菜共养设备">
    <div class="page-heading">
      <div>
        <h1>鱼菜共养台架</h1>
        <p>ESP32-P4/C6 · 桌面鱼菜共养</p>
      </div>
      <div class="actions"><span class="lesson-state" :class="{ online: status?.online }">
        <b />{{ error ? '服务连接失败' : !status ? '连接中' : !status.enabled ? '未配置主板' : status.online ? '主板在线' : '主板离线' }}
      </span><button @click="emit('assistant')">AI 知识问答</button></div>
    </div>

    <p v-if="error" class="notice" role="alert">{{ error }}</p>
    <p v-else-if="status?.enabled && !status.online" class="notice">等待主板经同一局域网发送数据。</p>
    <p v-else-if="status && !status.enabled" class="notice">请在部署电脑配置主板密钥。</p>

    <div class="rack-readings">
      <section class="panel">
        <div class="panel-heading"><h2>种植箱与鱼缸</h2><small>{{ timedCirculation ? '水位估算' : 'YW01' }}</small></div>
        <dl class="rack-values">
          <div><dt>上层液位</dt><dd>{{ reading(level?.upper, '%') }}</dd></div>
          <div><dt>下层液位</dt><dd>{{ reading(level?.lower, '%') }}</dd></div>
          <div><dt>下层 TDS 信号</dt><dd>{{ reading(sample?.tdsMv, 'mV') }}</dd></div>
          <div>
            <dt>pH <span v-if="sample?.phSource === 'simulated'" class="tag ph-demo">模拟值</span></dt>
            <dd>{{ reading(sample?.ph, '', 2) }}</dd>
          </div>
        </dl>
      </section>
      <section class="panel">
        <div class="panel-heading"><h2>水温</h2><small>DS18B20</small></div>
        <dl class="rack-values">
          <div><dt>{{ sample?.tempMapped ? '上层水温' : '探头 0' }}</dt><dd>{{ reading(sample?.temp0, '°C', 1) }}</dd></div>
          <div><dt>{{ sample?.tempMapped ? '下层水温' : '探头 1' }}</dt><dd>{{ reading(sample?.temp1, '°C', 1) }}</dd></div>
        </dl>
        <p v-if="sample && !sample.tempMapped" class="rack-note">烧录前绑定两个探头的 ROM 编号，即可显示上下层。</p>
      </section>
    </div>

    <section class="panel control-panel">
      <div class="panel-heading">
        <h2>水循环与增氧</h2>
        <small>{{ sample ? (modes[sample.mode] ?? '等待模式') : '等待设备状态' }}</small>
      </div>
      <div v-for="[name, icon, on] in actuators" :key="name" class="actuator">
        <i :class="'ri-' + icon" aria-hidden="true" /><div><h3>{{ name }}</h3></div>
        <span class="tag">{{ !sample ? '状态未知' : on ? '主板输出已开启' : '主板输出已关闭' }}</span>
      </div>
      <p v-if="sample?.fault" class="notice rack-note" role="alert">主板故障 E{{ sample.fault }} · {{ faults[sample.fault] ?? '请检查台架' }}</p>
      <p v-else-if="timedCirculation" class="rack-note">提升和回流交替运行，切换时短暂停泵。增氧独立启停。</p>
      <p v-else-if="sample && !sample.ready" class="rack-note">台架模式，泵负载尚未解锁。</p>
      <p v-else-if="sample && !sample.valid" class="rack-note">等待有效液位，启动操作已锁定。</p>
      <p v-else-if="sample?.upperWet === false || sample?.lowerWet === false" class="rack-note">
        {{ sample.lowerWet === false ? '下层缺水，提升和增氧已锁定。' : '' }}
        {{ sample.upperWet === false ? '上层水位过低，回流已锁定。' : '' }}
      </p>
      <p v-if="sample && sample.protocol < 2" class="rack-note">请更新主板固件以启用网页增氧和灯带控制。</p>
      <p v-if="status?.enabled && !status.can_control" class="rack-note">控制需使用启用密码登录的教师或管理员账号。</p>
      <div v-if="status?.can_control" class="actions rack-actions">
        <button v-for="[action, label] in visibleCommands" :key="action" type="button"
          :class="{ primary: action === 'A' }" :disabled="busy || !allow(action)"
          @click="emit('command', { action, label })">{{ label }}</button>
      </div>
      <div class="panel-bottom">
        <span v-if="status?.pending" role="status">等待主板领取{{ (timedCirculation && circulationLabels[status.pending]) || commandLabels[status.pending] }}请求</span>
        <span v-if="status?.received_at">最近接收 {{ new Date(status.received_at).toLocaleTimeString('zh-CN') }}</span>
      </div>
    </section>
    <section v-if="sample?.protocol === 2" class="panel rack-camera">
      <div class="panel-heading"><h2>WS2812 补光</h2><small>{{ lightLabels[sample.led] || '等待设备状态' }}</small></div>
      <p class="rack-note">两根灯带各 29 颗，蓝 7、紫 7、红 7、白 8。</p>
      <div v-if="status?.can_control" class="actions rack-actions">
        <button v-for="[action, label] in lightCommands" :key="action" type="button"
          :disabled="busy || !allow(action)" @click="emit('command', { action, label })">{{ label }}</button>
      </div>
    </section>
    <section v-if="status?.enabled" class="panel rack-camera">
      <div class="panel-heading"><h2>P4 摄像头</h2><button type="button" @click="emit('recognize')">番茄识别</button></div>
      <div class="rack-camera-view">
        <img v-if="camera?.image && !previewFailed" :src="camera.image" alt="P4 USB 摄像头最新抓拍" @error="previewFailed = true" />
        <p v-else>{{ cameraError || (camera?.stale ? '超过 30 秒未收到新照片' : previewFailed ? '正在等待下一张照片' : '等待 P4 上传照片') }}</p>
      </div>
      <p v-if="cameraStates[sample?.cameraState]" class="rack-note">{{ cameraStates[sample.cameraState] }}</p>
      <div class="panel-bottom" v-if="camera?.received_at">
        <span>后端最近接收 {{ new Date(camera.received_at).toLocaleTimeString('zh-CN') }}</span>
      </div>
    </section>
    <p v-if="recordError" class="notice">识别记录读取失败 · {{ recordError }}</p>
    <RecognitionGallery v-else class="rack-camera" :rows="records" @open="emit('recognize')" />
  </section>
</template>

<style scoped>
.rack-readings { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(100%, 300px), 1fr)); gap: 12px; margin-bottom: 12px; }
.rack-values { display: flex; flex-wrap: wrap; gap: 18px; margin: 0; padding: 14px 18px; }
.rack-values dt { color: #526d65; font-size: 13px; }
.rack-values dd { margin: 5px 0 0; font-size: 22px; font-weight: 650; }
.rack-note, .rack-actions { margin: 12px 18px; }
.rack-actions { flex-wrap: wrap; }
.ph-demo { color: #7d4f04; background: #fff1d8; }
.rack-camera { margin-top: 12px; }
.rack-camera-view { min-height: 112px; padding: 12px; display: grid; place-items: center; background: #f1f7f3; }
.rack-camera-view img { display: block; width: 100%; max-height: 340px; object-fit: contain; }
</style>
