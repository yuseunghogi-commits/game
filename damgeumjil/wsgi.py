"""WSGI entry point. Local development: APP_ENV=development python wsgi.py"""
from app import create_app

app = application = create_app()

if __name__ == "__main__":
    import os
    app.run(host="127.0.0.1", port=int(os.environ.get("PORT", 5000)), threaded=True)
