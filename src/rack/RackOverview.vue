<script setup>
import { computed } from 'vue';
import RackCircuit from './RackCircuit.vue';
import RackCameraPreview from './RackCameraPreview.vue';
import { levelCaption, reading, statusText, timedMode } from './rack-model';

const props = defineProps({ sample: Object, status: Object, camera: Object, cameraError: String, statusError: String });
const metrics = computed(() => {
  const data = props.sample;
  const levels = data && (data.mode === timedMode || data.valid);
  return [
    { title: '上层液位', value: levels ? data.upper : null, unit: '%', note: levelCaption(data, levels ? data.upper : null), icon: 'drop-line', tone: 'water' },
    { title: '下层液位', value: levels ? data.lower : null, unit: '%', note: levelCaption(data, levels ? data.lower : null), icon: 'water-flash-line', tone: 'blue' },
    { title: '水温', probes: [
      { name: data?.tempMapped ? '上层' : '探头 1', value: data?.temp0 },
      { name: data?.tempMapped ? '下层' : '探头 2', value: data?.temp1 },
    ], note: data?.tempMapped ? 'DS18B20' : [data?.temp0, data?.temp1].some(Number.isFinite) ? '层位待绑定' : '暂无探头读数', icon: 'temp-hot-line', tone: 'amber' },
    { title: '水体 pH', value: data?.ph, digits: 2, unit: '', note: data?.phSource === 'simulated' ? '模拟值' : data?.phSource === 'measured' ? '实测值' : '暂无读数', icon: 'flask-line', tone: 'violet' },
  ];
});
const outputs = computed(() => {
  const data = props.sample;
  return [
    { label: '下层提升泵', icon: 'arrow-up-circle-line', on: data?.pump === 1 },
    { label: '上层回流泵', icon: 'arrow-down-circle-line', on: data?.pump === 2 },
    { label: '增氧泵', icon: 'bubble-chart-line', on: data?.air },
    { label: '四色补光', icon: 'lightbulb-flash-line', on: data?.led === 'segmented', state: ({ off: '已关闭', segmented: '已点亮', disabled: '未启用', error: '驱动异常' })[data?.led] || '状态未知' },
  ];
});
</script>

<template>
  <div class="rack-page rack-overview">
    <section class="rack-hero" aria-labelledby="overview-title">
      <div class="hero-copy"><h1 id="overview-title">鱼菜共养<span>工作台</span></h1><p>上层种植番茄，下层养鱼。<br />查看双层水路、设备输出与番茄生长影像。</p>
        <div class="button-row"><a class="button primary" href="#control"><i class="ri-equalizer-2-line" aria-hidden="true" />设备控制</a><a class="button translucent" href="#environment">查看环境 <i class="ri-arrow-right-line" aria-hidden="true" /></a></div>
      </div>
      <img class="hero-illustration" src="/assets/aquaponics/rack-hero.webp" alt="双层种植与鱼缸一体化台架示意" fetchpriority="high" />
      <small class="illustration-caption">台架示意</small>
    </section>
    <p v-if="statusError" class="inline-alert" role="status"><i class="ri-error-warning-line" aria-hidden="true" /> 环境数据暂时无法读取。{{ statusError }}</p>
    <div class="rack-metrics" aria-label="当前环境读数">
      <article v-for="metric in metrics" :key="metric.title" class="surface metric">
        <span class="tile-icon" :class="metric.tone"><i :class="'ri-' + metric.icon" aria-hidden="true" /></span>
        <div><h2>{{ metric.title }}</h2>
          <dl v-if="metric.probes" class="metric-probes"><div v-for="probe in metric.probes" :key="probe.name"><dt>{{ probe.name }}</dt><dd>{{ reading(probe.value, 2) }}<small v-if="Number.isFinite(probe.value)"> °C</small></dd></div></dl>
          <div v-else class="metric-value">{{ reading(metric.value, metric.digits) }}<small v-if="Number.isFinite(metric.value)">{{ metric.unit }}</small></div>
          <span class="metric-note">{{ metric.note }}</span>
        </div>
      </article>
    </div>
    <div class="rack-overview-grid">
      <section class="surface panel-pad">
        <div class="surface-heading"><div><h2>双层循环水路</h2><p>{{ sample?.mode === timedMode ? '定时交替 · 液位为估算' : '提升、回流与增氧输出' }}</p></div><a href="#control" class="text-link">控制 <i class="ri-arrow-right-s-line" aria-hidden="true" /></a></div>
        <RackCircuit :sample="sample" />
      </section>
      <section class="surface panel-pad">
        <div class="surface-heading"><div><h2>种植区抓拍</h2><p>来自主板的 USB 摄像头</p></div><a href="#camera" class="text-link">识别 <i class="ri-arrow-right-s-line" aria-hidden="true" /></a></div>
        <RackCameraPreview :camera="camera" :camera-error="cameraError" :sample="sample" />
      </section>
    </div>
    <section class="surface panel-pad">
      <div class="surface-heading"><div><h2>设备实际输出</h2><p>根据主板最近一次上报更新</p></div><a href="#control" class="text-link">查看详情 <i class="ri-arrow-right-s-line" aria-hidden="true" /></a></div>
      <div class="output-grid"><div v-for="output in outputs" :key="output.label" class="output-item"><span class="tile-icon" :class="{water:output.on}"><i :class="'ri-' + output.icon" aria-hidden="true" /></span><div><strong>{{ output.label }}</strong><small :class="{ good: output.on }">{{ output.state || statusText(output.on, Boolean(sample)) }}</small></div></div></div>
    </section>
  </div>
</template>
