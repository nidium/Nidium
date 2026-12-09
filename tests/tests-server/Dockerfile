FROM python:3.12-slim

WORKDIR /home/nidium/tests

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# The certificate is self-signed (localhost) : the tests don't verify it
COPY server.py localhost.cert localhost.key nidium_32x32.png ./

EXPOSE 8888 8443

CMD ["python", "server.py", "--ssl"]
