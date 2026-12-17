export const DOWNLOAD_URL = 'https://github.com/ufna/VaCuus/releases'
export const TERMS_URL = '/terms'
export const CONTACT_EMAIL = 'ufna@ufna.dev'

export const TELEGRAM = 'https://t.me/ufna4'
export const PAY = 'https://pay.vacuus.ufna.dev'
export const INVOICE = 'https://optcode.team/vacuus/api/consultation'

export const services = [
  {
    key: 'consultation', title: 'Project consultation', price: '$249', unit: '60-minute call',
    description: 'Bring one UI problem. Review a screen, trace a slow HUD or plan your move from UMG.',
    included: ['Private review with the author', 'Written recommendations', 'One follow-up within seven days'],
    action: 'Get a certificate'
  },
  {
    key: 'engineering', title: 'Custom engineering', price: '$990', unit: 'per project', from: true,
    description: 'Get your first screen running in Unreal or connect a working prototype to gameplay data.',
    included: ['Scope and quote agreed up front', 'Implementation for your project', 'Verification and handover'],
    action: 'Contact the author'
  }
]
