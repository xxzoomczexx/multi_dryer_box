FROM python:3.12-slim
RUN pip install --no-cache-dir "paho-mqtt>=2,<3"
WORKDIR /app
COPY notify.py .
CMD ["python", "-u", "notify.py"]
