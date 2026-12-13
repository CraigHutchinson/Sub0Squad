// Bootstrap the Sub0Canvas viewer shell for Sub0Squad (Front Door F1, SQ0-SQ3).
'use strict';
(function () {
  const params = new URLSearchParams(window.location.search);
  const sourceMode = params.get('archive') === '1' ? 'archive' : 'live';

  function mountViewer(extensions) {
    window.S0View = window.S0CanvasViewer.mount(document.body, {
      demo: window.SUB0CANVAS_DEMO,
      route: window.S0CanvasViewer.browserRoute(window),
      bundle: params.get('bundle'),
      fetch: window.S0Session.fetch,
      provider: window.S0CanvasProviders.createHttpProvider('/rpc', {
        schema: 'canvas-event-provider-1',
        members: { source: sourceMode },
        fetch: window.S0Session.fetch,
      }),
      activity: true,
      providerPollMs: sourceMode === 'archive' ? 0 : undefined,
      extensions,
    });
  }

  window.S0Session.fetch('squad-extension.json')
    .then((response) => {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.json();
    })
    .then((extension) => mountViewer([extension]))
    .catch((error) => {
      mountViewer([]);
      const problems = document.getElementById('problems');
      if (problems) {
        problems.textContent = 'Could not load Sub0Squad extension: ' + (error?.message ?? String(error));
        problems.hidden = false;
      }
    });
})();
