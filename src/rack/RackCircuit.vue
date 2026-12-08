<script setup>
import { computed } from 'vue';
import { reading, statusText, timedMode } from './rack-model';

const props = defineProps({ sample: Object });
const link = computed(() => Boolean(props.sample));
const level = key => reading(props.sample?.mode === timedMode || props.sample?.valid ? props.sample[key] : null);
</script>

<template>
  <div class="circuit" aria-label="循环水路示意">
    <div class="water-pipe lift-pipe" :class="{ flowing: sample?.pump === 1 }"><i class="ri-arrow-up-s-line" aria-hidden="true" /></div>
    <div class="water-pipe return-pipe" :class="{ flowing: sample?.pump === 2 }"><i class="ri-arrow-down-s-line" aria-hidden="true" /></div>
    <div class="circuit-label lift-label"><span>下层提升泵</span><small>{{ statusText(sample?.pump === 1, link) }}</small></div>
    <div class="circuit-label return-label"><span>上层回流泵</span><small>{{ statusText(sample?.pump === 2, link) }}</small></div>
    <div class="circuit-vessels">
      <div class="vessel upper-vessel"><i class="ri-plant-line" aria-hidden="true" /><div><strong>上层种植箱</strong><small>番茄种植区</small></div><span>{{ level('upper') }}<small v-if="level('upper') !== '—'">%</small></span></div>
      <div class="vessel lower-vessel"><i class="ri-fish-line" aria-hidden="true" /><div><strong>下层鱼缸</strong><small>鱼缸与蓄水区</small></div><span>{{ level('lower') }}<small v-if="level('lower') !== '—'">%</small></span></div>
    </div>
    <div class="circuit-air" :class="{ flowing: sample?.air }"><i class="ri-bubble-chart-line" aria-hidden="true" /> 增氧泵 <strong>{{ statusText(sample?.air, link) }}</strong></div>
  </div>
</template>
