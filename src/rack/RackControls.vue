<script setup>
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue';
import { api } from '../api';
import RackCircuit from './RackCircuit.vue';
import { actions, dateTime, faults, statusText, timedMode } from './rack-model';

const props = defineProps({ status: Object, sample: Object, busy: String, statusError: String });
defineEmits(['command']);
const events = ref([]);
const activityError = ref('');
const lifetime = new AbortController();
const eventStates = { queued: '等待主板领取', dispatched: '已交付主板', blocked: '被主板状态拦截', expired: '领取超时', superseded: '已替换' };
const isTimed = computed(() => props.sample?.mode === timedMode);
const enabled = action => props.status?.allowed_actions?.includes(action) && (!props.busy || action === 'S');
const led = computed(() => ({ off: '已关闭', segmented: '四色已点亮', disabled: '未启用', error: '驱动异常' })[props.sample?.led] || '状态未知');
const pulse = computed(() => props.sample?.pump === 1 ? '当前为提升阶段' : props.sample?.pump === 2 ? '当前为回流阶段' : props.sample ? '当前无水泵输出' : '状态未知');
const fault = computed(() => props.sample?.fault ? faults[props.sample.fault] || `主板故障 ${props.sample.fault}` : '');
let timer, readingActivity = false;

async function refreshActivity() {
  if (readingActivity || !props.status?.can_control) return;
  readingActivity = true;
  try {
    events.value = await api('/aquaponics/activity', undefined, 'GET', { signal: AbortSignal.any([lifetime.signal, AbortSignal.timeout(3500)]) });
    activityError.value = '';
  } catch (error) {
    if (!lifetime.signal.aborted) activityError.value = error.message;
  } finally { readingActivity = false; }
}
watch(() => [props.status?.can_control, props.status?.pending], refreshActivity);
onMounted(() => { void refreshActivity(); timer = setInterval(refreshActivity, 2500); });
onBeforeUnmount(() => { clearInterval(timer); lifetime.abort(); });
</script>

<template>
  <div class="rack-page">
    <div class="page-heading"><div><h1>设备控制</h1><p>分别管理水循环、鱼缸增氧和种植区补光。</p></div><button class="button stop" :disabled="!enabled('S') || busy === 'S'" title="停止提升泵、回流泵和增氧泵" @click="$emit('command', 'S')"><i class="ri-stop-circle-line" aria-hidden="true" />{{ busy === 'S' ? '正在发送停泵' : '全部停泵' }}</button></div>
    <p v-if="statusError" class="inline-alert" role="status"><i class="ri-error-warning-line" aria-hidden="true" /> 设备服务连接异常。{{ statusError }}</p>
    <p v-else-if="!status?.online || !status?.can_control" class="callout"><i class="ri-information-line" aria-hidden="true" />{{ !status ? '正在读取设备状态。' : !status.enabled ? '服务端尚未启用主板密钥。' : !status.online ? '主板离线，请检查 P4 供电与 Wi-Fi。' : '当前身份可查看设备，教师或管理员可发送控制。' }}</p>
    <p v-if="status?.pending" class="callout" role="status"><i class="ri-time-line" aria-hidden="true" /> {{ actions[status.pending] }}等待主板领取。</p>
    <div v-if="fault" class="inline-alert fault-banner" role="status"><span><i class="ri-error-warning-line" aria-hidden="true" /> {{ fault }}</span><button v-if="!isTimed" class="button" :disabled="!enabled('X')" @click="$emit('command', 'X')">复位故障</button></div>
    <div class="control-layout">
      <section class="surface panel-pad pump-surface">
        <div class="surface-heading"><div class="tile-heading"><span class="tile-icon water"><i class="ri-loop-left-line" aria-hidden="true" /></span><div><h2>双泵循环</h2><p>{{ pulse }}</p></div></div><span v-if="sample" class="tag" :class="{water: sample.pump}">{{ isTimed ? '定时交替' : '液位控制' }}</span></div>
        <RackCircuit :sample="sample" />
        <ol v-if="isTimed" class="cycle-steps" aria-label="双泵循环顺序"><li>提升 4 秒</li><li>间隔 1 秒</li><li>回流 4 秒</li><li>间隔 1 秒</li></ol>
        <div class="button-row control-actions"><button class="button primary" :disabled="!enabled('A')" @click="$emit('command', 'A')"><i class="ri-play-circle-line" aria-hidden="true" />启动双泵循环</button><template v-if="sample && !isTimed"><button class="button" :disabled="!enabled('L')" @click="$emit('command', 'L')">提升一次</button><button class="button" :disabled="!enabled('R')" @click="$emit('command', 'R')">回流一次</button></template></div>
        <p v-if="status?.action_reasons?.A" class="metric-note">{{ status.action_reasons.A }}</p>
      </section>
      <div class="control-side">
        <section class="surface panel-pad">
          <div class="surface-heading"><div class="tile-heading"><span class="tile-icon blue"><i class="ri-bubble-chart-line" aria-hidden="true" /></span><div><h2>鱼缸增氧</h2><p v-if="isTimed">开启后运行 4 秒，间隔 4 秒</p><p v-else>下层鱼缸的增氧泵</p></div></div></div>
          <p class="current-output"><span>当前输出</span><strong :class="{good:sample?.air}">{{ sample ? sample.air ? '运行中' : '当前未输出' : statusText(false, false) }}</strong></p>
          <div class="button-row"><button class="button primary" :disabled="!enabled('O')" @click="$emit('command', 'O', isTimed ? '启动增氧循环' : '开启增氧')">{{ isTimed ? '启动增氧循环' : '开启增氧' }}</button><button class="button" :disabled="!enabled('B')" @click="$emit('command', 'B')">停止增氧</button></div>
          <p v-if="status?.action_reasons?.O" class="metric-note">{{ status.action_reasons.O }}</p>
        </section>
        <section class="surface panel-pad lighting-surface">
          <div class="surface-heading"><div class="tile-heading"><span class="tile-icon amber"><i class="ri-sun-line" aria-hidden="true" /></span><div><h2>种植区补光</h2><p>两条 WS2812 灯带</p></div></div></div>
          <div class="light-swatches" aria-label="补光的蓝、紫、红、白四色"><span>蓝</span><span>紫</span><span>红</span><span>白</span></div>
          <p class="current-output"><span>当前输出</span><strong :class="{good:sample?.led === 'segmented'}">{{ led }}</strong></p>
          <div class="button-row"><button class="button primary" :disabled="!enabled('N')" @click="$emit('command', 'N')">开启四色补光</button><button class="button" :disabled="!enabled('F')" @click="$emit('command', 'F')">关闭补光</button></div>
          <p v-if="status?.action_reasons?.N" class="metric-note">{{ status.action_reasons.N }}</p>
        </section>
      </div>
    </div>
    <section v-if="status?.can_control" class="surface panel-pad">
      <div class="surface-heading"><div><h2>近期网页指令</h2><p>指令领取进度。泵和灯带的状态以主板回报为准。</p></div></div>
      <p v-if="activityError" class="inline-alert" role="status">指令记录暂时不可读取。{{ activityError }}</p>
      <ul v-if="events.length" class="activity-list"><li v-for="entry in events.slice(0, 10)" :key="entry.id"><span><strong>{{ actions[entry.action] }}</strong><small v-if="entry.detail">{{ entry.detail }}</small></span><time :datetime="entry.at">{{ dateTime(entry.at) }}</time><span class="tag" :class="entry.state === 'dispatched' ? 'water' : entry.state === 'queued' ? 'amber' : ''">{{ eventStates[entry.state] }}</span></li></ul>
      <p v-else-if="!activityError" class="muted">当前服务会话暂无网页指令。</p>
    </section>
  </div>
</template>
