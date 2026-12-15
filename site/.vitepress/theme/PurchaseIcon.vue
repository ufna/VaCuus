<script setup>
defineProps({ channel: { type:String, required:true } })
</script>

<template>
  <svg class="vc-channel" width="21" height="21" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
    <!-- Fab's storefront mark, from https://static.fab.com/static/builds/web/dist/frontend/assets/images/common/favicon/6da454a8eef5c53927249f8ad16eb5d7-v1.svg -->
    <g v-if="channel==='fab'">
      <path d="M19.9685 10.3752H10.7483L10.5046 11.6247H19.2217L18.8713 13.4111C21.7765 9.36029 22.6495 5.21198 20.7187 3.28117C18.5048 1.06732 13.3757 2.53957 8.82086 6.53462H20.7001L19.9685 10.3752Z"/>
      <path d="M9.39216 17.4159H3.29625L4.39709 11.678C2.08938 15.3651 1.52326 18.961 3.28101 20.7187C5.68866 23.1264 11.5439 21.1745 16.3592 16.3593C16.8659 15.8526 17.3409 15.3343 17.7824 14.8096H9.8952L9.39216 17.4159Z"/>
      <path d="M5.38429 6.53492L8.82086 6.53462C8.42233 6.88441 8.02838 7.25338 7.64081 7.64094C6.34131 8.94043 5.25022 10.3152 4.39709 11.678L5.38429 6.53492Z"/>
    </g>
    <g v-else-if="channel==='invoice'">
      <rect x="1" y="4.5" width="22" height="15" rx="2" fill="#fff"/>
      <path d="M1 9.5h22v5H1z" fill="#154ac5"/>
      <path d="M1 14.5h22v3a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2z" fill="#ec3643"/>
      <rect x="1" y="4.5" width="22" height="15" rx="2" stroke="currentColor" stroke-opacity=".22" fill="none"/>
    </g>
    <g v-else>
      <circle cx="12" cy="12" r="10.2" fill="none" stroke="currentColor" stroke-width="1.9"/>
      <path d="m12 4.5 4.9 7.3-4.9 2.8-4.9-2.8zm0 11.6 4.8-2.8-4.8 6.2-4.8-6.2z"/>
    </g>
  </svg>
</template>
