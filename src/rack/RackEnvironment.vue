<script setup>
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue';
import { api } from '../api';
import { init, use } from 'echarts/core';
import { LineChart } from 'echarts/charts';
import { GridComponent, TooltipComponent } from 'echarts/components';
import { CanvasRenderer } from 'echarts/renderers';
import { dateTime, levelCaption, reading, timedMode } from './rack-model';

use([LineChart, GridComponent, TooltipComponent, CanvasRenderer]);

const props = defineProps({ sample: Object, receivedAt: String });
const windowOptions = { '1h': '1 小时', '6h': '6 小时', '24h': '24 小时' };
const groups = {
  level: { label: '液位', unit: '%', digits: 0, fields: [['上层液位', 'upperLevel'], ['下层液位', 'lowerLevel']] },
  temp: { label: '水温', unit: '°C', digits: 1, fields: [['上层水温', 'temp0'], ['下层水温', 'temp1']] },
  tds: { label: 'TDS 信号', unit: 'mV', digits: 0, fields: [['TDS 信号', 'tdsMv']] },
  ph: { label: 'pH', unit: '', digits: 2, fields: [['实测 pH', 'ph']] },
};
const period = ref('1h');
const group = ref('level');
const result = ref(null);
const error = ref('');
const chartEl = ref(null);
let request, timer, chart, sizing;
const hasUnmappedTemperatures = computed(() => !props.sample?.tempMapped && [props.sample?.temp0, props.sample?.temp1].some(Number.isFinite));
const tanks = computed(() => [['上层种植箱', 'plant', 'upper', 'temp0'], ['下层鱼缸', 'fish', 'lower', 'temp1']].map(([name, icon, key, temp]) => ({
  name, icon, value: props.sample?.mode === timedMode || props.sample?.valid ? props.sample[key] : null,
  temp: props.sample?.tempMapped ? props.sample[temp] : null,
  wet: props.sample?.mode !== timedMode && props.sample?.valid ? props.sample[`${key}Wet`] : null,
})));
const selected = computed(() => groups[group.value]);
const chartSeries = computed(() => selected.value.fields.map(([name, field]) => ({
  name, data: (result.value?.samples || []).map(row => [new Date(row.ts).getTime(), group.value !== 'temp' || row.tempMapped ? row[field] : null]),
})));
const summaries = computed(() => chartSeries.value.map(({ name, data }) => {
  const values = data.map(point => point[1]).filter(Number.isFinite);
  return { name, min: values.length ? Math.min(...values) : null, max: values.length ? Math.max(...values) : null, count: values.length };
}));
const hasData = computed(() => summaries.value.some(item => item.count));
const historyNote = computed(() => ({
  level: result.value?.samples.some(row => row.levelSource === 'estimated') ? '此时段包含估算液位。' : '显示有效的液位记录。',
  temp: '只绘制已区分上下层的温度记录。', tds: '显示传感器电压，保留原始 mV 单位。', ph: '只保存实测 pH。',
})[group.value]);

async function refreshHistory() {
  request?.abort();
  const controller = new AbortController();
  request = controller;
  try {
    const data = await api(`/aquaponics/history?window=${period.value}`, undefined, 'GET', { signal: AbortSignal.any([controller.signal, AbortSignal.timeout(5000)]) });
    if (!controller.signal.aborted) { result.value = data; error.value = ''; }
  } catch (e) {
    if (!controller.signal.aborted) error.value = e.message;
  }
}

const colors = ['#087964', '#2876bc'];
watch([result, group], async () => {
  await nextTick();
  if (!chartEl.value || !result.value) return;
  if (!hasData.value) return;
  if (!chart) {
    chart = init(chartEl.value);
    sizing = new ResizeObserver(() => chart?.resize());
    sizing.observe(chartEl.value);
  }
  const maxGap = result.value.step_seconds * 1500;
  const series = chartSeries.value.map(({ name, data }, index) => ({
    name, type: 'line', connectNulls: false, symbolSize: 5, showSymbol: data.filter(point => Number.isFinite(point[1])).length < 10,
    lineStyle: { width: 2 }, itemStyle: { color: colors[index] },
    data: data.flatMap((point, i) => i && point[0] - data[i - 1][0] > maxGap ? [[data[i - 1][0] + maxGap / 2, null], point] : [point]),
  }));
  chart.setOption({
    animation: false, grid: { left: 63, right: 22, top: 18, bottom: 32 }, tooltip: { trigger: 'axis', confine: true },
    xAxis: { type: 'time', min: result.value.from * 1000, max: result.value.to * 1000, axisLabel: { color: '#4b625b' }, splitNumber: 5 },
    yAxis: { type: 'value', scale: true, axisLabel: { color: '#4b625b', formatter: `{value} ${selected.value.unit}` }, splitLine: { lineStyle: { color: '#e1ebe6' } } },
    series,
  }, true);
  chart.resize();
});
watch(period, () => { result.value = null; error.value = ''; void refreshHistory(); });
onMounted(() => { void refreshHistory(); timer = setInterval(refreshHistory, 30000); });
onBeforeUnmount(() => { request?.abort(); clearInterval(timer); sizing?.disconnect(); chart?.dispose(); });
</script>

<template>
  <div class="rack-page">
    <div class="page-heading"><div><h1>环境监测</h1><p>按水箱查看液位与水温，追踪水质信号的变化。</p></div><time v-if="receivedAt" class="muted" :datetime="receivedAt">最近数据 {{ dateTime(receivedAt) }}</time></div>
    <div class="three-columns">
      <section v-for="tank in tanks" :key="tank.name" class="surface panel-pad">
        <div class="tile-heading"><span class="tile-icon" :class="tank.icon === 'fish' ? 'blue' : 'water'"><i :class="`ri-${tank.icon}-line`" aria-hidden="true" /></span><h2>{{ tank.name }}</h2></div>
        <dl class="reading-list"><div><dt>液位</dt><dd>{{ reading(tank.value) }}<small v-if="Number.isFinite(tank.value)">%</small></dd></div><div><dt>水温</dt><dd v-if="hasUnmappedTemperatures"><span class="tag amber">层位待绑定</span></dd><dd v-else>{{ reading(tank.temp, 2) }}<small v-if="Number.isFinite(tank.temp)">°C</small></dd></div></dl>
        <p class="metric-note">{{ levelCaption(sample, tank.value) }}<template v-if="tank.wet != null"> · 数字探头{{ tank.wet ? '检测到水' : '未检测到水' }}</template></p>
      </section>
      <section class="surface panel-pad">
        <div class="tile-heading"><span class="tile-icon violet"><i class="ri-flask-line" aria-hidden="true" /></span><h2>水质信号</h2></div>
        <dl class="reading-list"><div><dt>pH <span v-if="sample?.phSource === 'simulated'" class="tag amber">模拟值</span><span v-else-if="sample?.phSource === 'measured'" class="tag water">实测</span></dt><dd>{{ reading(sample?.ph, 2) }}</dd></div><div><dt>TDS 信号</dt><dd>{{ reading(sample?.tdsMv) }}<small v-if="Number.isFinite(sample?.tdsMv)">mV</small></dd></div></dl>
        <p class="metric-note">TDS 保留原始电压。标定后可换算浓度。</p>
      </section>
    </div>
    <section v-if="hasUnmappedTemperatures" class="surface panel-pad" aria-labelledby="unmapped-probe-title">
      <div class="surface-heading"><div><h2 id="unmapped-probe-title">水温探头</h2><p>主板已收到水温，探头的上下层位置待绑定。</p></div></div>
      <dl class="reading-list"><div v-for="(temperature, index) in [sample.temp0, sample.temp1]" :key="index"><dt>探头 {{ index + 1 }}</dt><dd>{{ reading(temperature, 2) }}<small v-if="Number.isFinite(temperature)">°C</small></dd></div></dl>
    </section>
    <section class="surface panel-pad trend-surface">
      <div class="surface-heading"><div><h2>环境趋势</h2><p>主板在线时每 30 秒归档一条数据。</p></div><a class="button" :href="`/api/aquaponics/history.csv?window=${period}`" download><i class="ri-download-2-line" aria-hidden="true" /> 导出 CSV</a></div>
      <div class="trend-tools">
        <div class="segmented" role="group" aria-label="趋势指标"><button v-for="(item, key) in groups" :key="key" :aria-pressed="group === key" @click="group = key">{{ item.label }}</button></div>
        <div class="segmented" role="group" aria-label="时间范围"><button v-for="(label, key) in windowOptions" :key="key" :aria-pressed="period === key" @click="period = key">{{ label }}</button></div>
      </div>
      <p v-if="error" class="inline-alert" role="status">趋势读取失败。{{ error }} <button class="text-link" @click="refreshHistory">重试</button></p>
      <div v-show="hasData" ref="chartEl" class="trend-chart" role="img" :aria-label="`${windowOptions[period]}${selected.label}趋势图`" />
      <div v-if="!hasData && !error" class="empty-state compact"><i class="ri-line-chart-line" aria-hidden="true" /><p>{{ !result ? '正在加载历史数据' : `选定时段暂无${selected.label}记录` }}</p></div>
      <div class="trend-footer"><span>{{ historyNote }}</span><span v-for="(item, i) in summaries" v-show="item.count" :key="item.name" class="range-stat"><b :style="{background: colors[i]}" />{{ item.name }} {{ reading(item.min, selected.digits) }}–{{ reading(item.max, selected.digits) }} {{ selected.unit }}（{{ item.count }} 条）</span></div>
    </section>
  </div>
</template>
