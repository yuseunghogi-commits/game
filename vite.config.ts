import { defineConfig } from 'vite';
import { resolve } from 'node:path';

// Tauri 데스크톱 셸과 함께 쓰는 설정 (dev 서버 포트 고정, Windows WebView2 대상)
// yellowrooms.html: 별도 페이지로 제공되는 3D 실내 환경 프로토타입
export default defineConfig({
  clearScreen: false,
  server: { port: 5173, strictPort: true },
  build: {
    target: 'es2022',
    chunkSizeWarningLimit: 1200,
    rollupOptions: {
      input: {
        main: resolve(__dirname, 'index.html'),
        yellowrooms: resolve(__dirname, 'yellowrooms.html'),
      },
    },
  },
});
