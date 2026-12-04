/** @type {import('tailwindcss').Config} */
export default {
  content: ['./index.html', './src/**/*.{js,jsx}'],
  theme: {
    extend: {
      fontFamily: {
        sans: ['"Microsoft YaHei UI"', '"Segoe UI Variable"', 'system-ui', 'sans-serif'],
        mono: ['"Cascadia Code"', 'Consolas', '"Microsoft YaHei UI"', 'monospace'],
      },
    },
  },
  plugins: [],
};