import { defineConfig } from 'vite';
export default defineConfig({
  css:{postcss:{plugins:[]}},
  // epub.js imports jszip/dist/jszip while src/main.js imports jszip. Resolve both to one copy.
  resolve:{alias:[{find:/^jszip\/dist\/jszip$/,replacement:'jszip'}]}
});
