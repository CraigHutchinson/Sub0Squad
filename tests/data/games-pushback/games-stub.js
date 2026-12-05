export function createSnake(document) {
  return { move() {}, step() {}, getScore() { return 0; }, getStatus() { return 'playing'; } };
}
export function createPong(document) {
  return { movePaddle() {}, step() {}, getScore() { return 0; } };
}
