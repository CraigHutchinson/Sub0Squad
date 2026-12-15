/** The windows of a desktop: which are open, back to front. */
export function createWindows() {
  const order = [];
  const focus = (id) => {
    const at = order.indexOf(id);
    if (at < 0) return false;
    order.splice(at, 1);
    order.push(id);
    return true;
  };
  return {
    /** Open a window, or bring it to the front when it is open already. */
    open(id) {
      if (!focus(id)) order.push(id);
      return id;
    },
    close(id) {
      const at = order.indexOf(id);
      if (at >= 0) order.splice(at, 1);
    },
    focus,
    /** The open windows, back to front. */
    list: () => [...order],
    /** The window in front, or null when none is open. */
    top: () => (order.length ? order[order.length - 1] : null),
  };
}
