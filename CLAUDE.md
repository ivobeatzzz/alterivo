# Plugins IVO · instrucciones de trabajo

Plugins de audio de IVO Beatz en JUCE (C++): alterIVO (carpeta raíz, `Source/`), chainIVO, levelIVO, reverseIVO y voxIVO. VST3 y AU para Mac (de momento sólo Mac: Windows está apagado en los workflows hasta que IVO lo pida). Los instaladores se compilan con GitHub Actions al lanzarlos a mano (`workflow_dispatch`).

## Diseño de interfaces: usa las skills del proyecto

Antes de diseñar o cambiar la interfaz de un plugin:

1. **impeccable** (`.claude/skills/impeccable`): dirección visual, tipografía, espaciado, color y revisión final (`critique`, `polish`, `audit`). Modo «Operate»: precisión y lectura rápida antes que adorno.
2. **emil-design-eng** y las skills de animación de Emil Kowalski (`animate`, `choreograph`, `review-animations`, `apple-design`…): movimiento de mandos, medidores y transiciones.
3. **taste-skill** (`design-taste-frontend`): criterio visual y referencias. La marca IVO manda.

Si el usuario pasa un enlace de Figma, usa el MCP de Figma (`.mcp.json`). Para enseñar una propuesta de interfaz antes de tocar el C++, haz una maqueta en HTML y revísala con Playwright.

## Reglas de marca en todos los plugins IVO

**Estética nueva (diciembre 2026), la de ivobeatz.com:** negro y blanco minimalista, el lima sólo en LEDs y lo que está vivo, y el **IVO nuevo de la web** (inclinado, símbolo `ivo-mk`) abajo a la derecha. voxIVO ya la lleva (`voxIVO/Source/ui/Theme.h`, `drawIvoMark`); los demás plugins se pasarán a ella después. Hasta entonces, lo de abajo describe la estética anterior.

- Mismo logo IVO en todos (la firma de alterIVO: letras I V O gruesas y redondeadas en crema; la O es un anillo abierto por abajo, como el recorrido de un mando, con el punto lima dentro arriba a la derecha), abajo a la derecha. Archivos en `logo/`.
- Arriba a la izquierda, siempre igual: el nombre del plugin (palabra en minúscula + IVO) con su línea debajo, sin insignias ni iconos extra.
- Misma tipografía en todos (`fonts/`: Sora y Manrope). El color y el estilo de cada plugin pueden cambiar; la marca IVO no.
- Interfaces fáciles de usar y de leer, con algo de relieve (no planas).
