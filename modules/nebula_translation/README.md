# Nebula Translation

Reusable selection-translation service for Nebula applications.

The module depends only on `Nebula::ChatCore` and Qt Core/Network. It sends an
English-to-Simplified-Chinese request to any OpenAI Chat Completions compatible
endpoint, including local Ollama servers, and caches successful results in
memory.

UI controls and editor integration remain in the host application.
