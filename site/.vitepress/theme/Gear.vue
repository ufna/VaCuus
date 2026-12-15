<script setup>
import { ref } from 'vue'
import { gear } from '../../../Web/apps/northbound/src/expedition.ts'
defineProps({ selected: Number })
const emit = defineEmits(['select'])
const slots = ref([])
function move(i) {
  const next = (i+gear.length)%gear.length
  slots.value[next].focus()
  emit('select', next)
}
</script>
<template>
  <div class="slots" role="group" aria-label="Northbound equipment">
    <button v-for="(item,i) in gear" :key="item.id" ref="slots" type="button" :style="{'--index': i}" :aria-pressed="selected===i"
      :aria-label="item.name" @click="emit('select',i)" @keydown.left.prevent="move(i-1)" @keydown.right.prevent="move(i+1)">
      <span class="slot-art" :style="{ backgroundPosition: (i%3)*50+'% '+(i<3?0:100)+'%' }"></span>
    </button>
  </div>
</template>
