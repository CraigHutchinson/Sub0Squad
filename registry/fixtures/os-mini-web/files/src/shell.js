import { createWindows } from './wm/model.js';
import { clockText } from './apps/clock.js';

const APPS = [{ id: 'clock', title: 'Clock', body: () => clockText(new Date()) }];

/** Show the desktop: a button per app in the taskbar, and a window per open app. */
export function mount(document) {
  const desktop = document.getElementById('desktop');
  const taskbar = document.getElementById('taskbar');
  const windows = createWindows();
  const draw = () => {
    for (const child of [...desktop.children]) child.remove();
    for (const id of windows.list()) {
      const app = APPS.find((a) => a.id === id);
      const frame = document.createElement('section');
      frame.dataset.window = id;
      frame.className = id === windows.top() ? 'window front' : 'window';
      const title = document.createElement('h2');
      title.textContent = app.title;
      const close = document.createElement('button');
      close.dataset.close = id;
      close.textContent = 'x';
      close.addEventListener('click', () => { windows.close(id); draw(); });
      const body = document.createElement('p');
      body.textContent = app.body();
      frame.append(title, close, body);
      desktop.appendChild(frame);
    }
  };
  for (const app of APPS) {
    const button = document.createElement('button');
    button.dataset.app = app.id;
    button.textContent = app.title;
    button.addEventListener('click', () => { windows.open(app.id); draw(); });
    taskbar.appendChild(button);
  }
  draw();
}
