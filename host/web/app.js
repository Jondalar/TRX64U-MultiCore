const r = await fetch('/v1/ui/hello').then(x => x.json())
document.querySelector('main').textContent = 'Host ' + (r.app || '') + ' ' + (r.version || '')
